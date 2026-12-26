#pragma once
#include "mob_back_arc.h"
#include "mob_back_project.h"
#include "mob_back_protocol.h"
#include <d3d9.h>
#include <cmath>
#include <cstring>

// In-process EndScene drawer for the visuals-only overlay. Discovery stays off
// the game thread. Per-frame work saves and restores only the state it changes.
namespace mobbackdraw {
using EndSceneFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *);

constexpr uintptr_t kGxDevicePtr = 0xC5DF88;
constexpr uintptr_t kGxDeviceOffset = 0x397C;
constexpr int kMaxFillVerts = 2048;
constexpr int kMaxLineVerts = 2048;

inline IDirect3DDevice9 *device = nullptr;
inline void **vtable = nullptr;
inline EndSceneFn originalEndScene = nullptr;
inline bool hooked = false;
inline MobBackShared *ipcSlot = nullptr;
inline HWND windowSlot = nullptr;
inline char status[96] = "overlay idle";

inline int discoverFailures = 0;
inline DWORD nextDiscoverAt = 0;
inline volatile LONG discoverBusy = 0;
inline HANDLE discoverThread = nullptr;

inline uint32_t cachedWorld = 0, cachedCamera = 0;
inline bool cameraChainOk = false;
inline DWORD lastScanAt = 0;
inline MobBackUnit cachedMobs[kMobBackMaxMobs];
inline int cachedMobCount = 0;
inline uint32_t cachedPlayerFaction = 0;
inline bool cachedPlayerFactionValid = false;
inline uint64_t cachedPlayerGuid = 0;
inline uint64_t cachedTargetGuid = 0;
inline MobBackVec3 cachedPlayerPos{};
inline bool cachedPlayerValid = false;

struct SavedState {
  D3DMATRIX world{}, view{}, proj{};
  DWORD zenable = 0, zwrite = 0, alpha = 0, src = 0, dst = 0, lighting = 0;
  DWORD cull = 0, fog = 0;
  IDirect3DBaseTexture9 *texture = nullptr;
  DWORD fvf = 0;
  IDirect3DVertexShader9 *vs = nullptr;
  IDirect3DPixelShader9 *ps = nullptr;
  D3DVIEWPORT9 viewport{};
};

struct ScreenVertex {
  float x, y, z, rhw;
  D3DCOLOR color;
};

inline void setStatus(MobBackShared *ipc, LONG code, const char *text) {
  std::strncpy(status, text, sizeof(status) - 1);
  status[sizeof(status) - 1] = 0;
  if (!ipc)
    return;
  mobBackWrite(ipc->hookStatus, code);
  std::strncpy(ipc->statusText, text, sizeof(ipc->statusText) - 1);
  ipc->statusText[sizeof(ipc->statusText) - 1] = 0;
}

inline bool readable(const void *p, size_t n) {
  MEMORY_BASIC_INFORMATION info{};
  if (!p || !VirtualQuery(p, &info, sizeof(info)))
    return false;
  if (info.State != MEM_COMMIT)
    return false;
  const auto start = reinterpret_cast<uintptr_t>(info.BaseAddress);
  const auto end = start + info.RegionSize;
  const auto at = reinterpret_cast<uintptr_t>(p);
  return at >= start && at + n <= end &&
         (info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ |
                          PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY |
                          PAGE_EXECUTE_WRITECOPY));
}

template <class T> inline bool readMem(uintptr_t address, T &out) {
  if (!readable(reinterpret_cast<void *>(address), sizeof(T)))
    return false;
  std::memcpy(&out, reinterpret_cast<void *>(address), sizeof(T));
  return true;
}

inline bool pointerOk(uint32_t p) {
  return p >= 0x10000 && p < 0xffff0000 && (p & 3) == 0;
}

inline bool looksLikeDevice(IDirect3DDevice9 *candidate, HWND window) {
  if (!readable(candidate, sizeof(void *)))
    return false;
  void **table = nullptr;
  std::memcpy(&table, static_cast<const void *>(candidate), sizeof(table));
  if (!readable(table, sizeof(void *) * 43))
    return false;
  HMODULE d3d = GetModuleHandleW(L"d3d9.dll");
  if (!d3d)
    return false;
  auto endScene = table[42];
  MEMORY_BASIC_INFORMATION info{};
  if (!VirtualQuery(endScene, &info, sizeof(info)) || info.AllocationBase != d3d)
    return false;
  D3DDEVICE_CREATION_PARAMETERS created{};
  if (FAILED(candidate->GetCreationParameters(&created)))
    return false;
  if (window && created.hFocusWindow && created.hFocusWindow != window)
    return false;
  return true;
}

inline IDirect3DDevice9 *deviceFromClient(HWND window) {
  if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) != 0x400000)
    return nullptr;
  if (!readable(reinterpret_cast<void *>(kGxDevicePtr), 4))
    return nullptr;
  uint32_t gx = 0;
  std::memcpy(&gx, reinterpret_cast<void *>(kGxDevicePtr), 4);
  if (gx < 0x10000 ||
      !readable(reinterpret_cast<void *>(uintptr_t(gx) + kGxDeviceOffset), 4))
    return nullptr;
  uint32_t raw = 0;
  std::memcpy(&raw, reinterpret_cast<void *>(uintptr_t(gx) + kGxDeviceOffset), 4);
  auto *candidate = reinterpret_cast<IDirect3DDevice9 *>(uintptr_t(raw));
  if (!looksLikeDevice(candidate, window))
    return nullptr;
  return candidate;
}

inline bool readCamera(MobBackCamera &cam) {
  cam = {};
  auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
  if (!base)
    return false;
  uint32_t world = 0, camera = 0;
  std::memcpy(&world, base + 0x77436c, 4);
  if (world < 0x10000)
    return false;
  if (world != cachedWorld || !cameraChainOk) {
    if (!readable(reinterpret_cast<void *>(uintptr_t(world) + 0x7e20), 4))
      return false;
    cachedWorld = world;
    cameraChainOk = false;
  }
  std::memcpy(&camera, reinterpret_cast<void *>(uintptr_t(world) + 0x7e20), 4);
  if (camera != cachedCamera || !cameraChainOk) {
    if (!readable(reinterpret_cast<void *>(uintptr_t(camera)), 0x48))
      return false;
    cachedCamera = camera;
    cameraChainOk = true;
  }
  auto *block = reinterpret_cast<unsigned char *>(uintptr_t(camera));
  std::memcpy(cam.pos, block + 8, 12);
  std::memcpy(cam.mat, block + 0x14, 36);
  std::memcpy(&cam.nearClip, block + 0x38, 4);
  std::memcpy(&cam.farClip, block + 0x3c, 4);
  std::memcpy(&cam.fov, block + 0x40, 4);
  cam.valid = true;
  if (!mobBackCameraValid(cam)) {
    cam.valid = false;
    return false;
  }
  return true;
}

inline bool backBufferTarget(IDirect3DDevice9 *dev) {
  IDirect3DSurface9 *target = nullptr, *back = nullptr;
  bool same = false;
  if (SUCCEEDED(dev->GetRenderTarget(0, &target)) && target &&
      SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) &&
      back)
    same = target == back;
  if (target)
    target->Release();
  if (back)
    back->Release();
  return same;
}

inline void captureState(IDirect3DDevice9 *dev, SavedState &s) {
  dev->GetTransform(D3DTS_WORLD, &s.world);
  dev->GetTransform(D3DTS_VIEW, &s.view);
  dev->GetTransform(D3DTS_PROJECTION, &s.proj);
  dev->GetRenderState(D3DRS_ZENABLE, &s.zenable);
  dev->GetRenderState(D3DRS_ZWRITEENABLE, &s.zwrite);
  dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s.alpha);
  dev->GetRenderState(D3DRS_SRCBLEND, &s.src);
  dev->GetRenderState(D3DRS_DESTBLEND, &s.dst);
  dev->GetRenderState(D3DRS_LIGHTING, &s.lighting);
  dev->GetRenderState(D3DRS_CULLMODE, &s.cull);
  dev->GetRenderState(D3DRS_FOGENABLE, &s.fog);
  dev->GetTexture(0, &s.texture);
  dev->GetFVF(&s.fvf);
  dev->GetVertexShader(&s.vs);
  dev->GetPixelShader(&s.ps);
  dev->GetViewport(&s.viewport);
}

inline void restoreState(IDirect3DDevice9 *dev, SavedState &s) {
  dev->SetTransform(D3DTS_WORLD, &s.world);
  dev->SetTransform(D3DTS_VIEW, &s.view);
  dev->SetTransform(D3DTS_PROJECTION, &s.proj);
  dev->SetRenderState(D3DRS_ZENABLE, s.zenable);
  dev->SetRenderState(D3DRS_ZWRITEENABLE, s.zwrite);
  dev->SetRenderState(D3DRS_ALPHABLENDENABLE, s.alpha);
  dev->SetRenderState(D3DRS_SRCBLEND, s.src);
  dev->SetRenderState(D3DRS_DESTBLEND, s.dst);
  dev->SetRenderState(D3DRS_LIGHTING, s.lighting);
  dev->SetRenderState(D3DRS_CULLMODE, s.cull);
  dev->SetRenderState(D3DRS_FOGENABLE, s.fog);
  dev->SetTexture(0, s.texture);
  if (s.texture)
    s.texture->Release();
  dev->SetFVF(s.fvf);
  dev->SetVertexShader(s.vs);
  if (s.vs)
    s.vs->Release();
  dev->SetPixelShader(s.ps);
  if (s.ps)
    s.ps->Release();
  dev->SetViewport(&s.viewport);
}

inline bool scanUnits() {
  cachedMobCount = 0;
  cachedPlayerValid = false;
  cachedPlayerFactionValid = false;
  cachedTargetGuid = 0;
  auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
  if (!base || reinterpret_cast<uintptr_t>(base) != 0x400000)
    return false;
  uint32_t connection = 0, manager = 0, current = 0;
  uint64_t playerGuid = 0, targetGuid = 0;
  if (!readMem(0xC79CE0, connection) || !pointerOk(connection) ||
      !readMem(uintptr_t(connection) + 0x2ED0, manager) || !pointerOk(manager) ||
      !readMem(uintptr_t(manager) + 0xC0, playerGuid) || !playerGuid ||
      !readMem(uintptr_t(manager) + 0xAC, current))
    return false;
  readMem(0xBD07B0, targetGuid);
  cachedPlayerGuid = playerGuid;
  cachedTargetGuid = targetGuid;

  uint32_t visited = 0;
  uint32_t previous = 0;
  const DWORD began = GetTickCount();
  while (current && !(current & 1) && visited < 2500) {
    if (GetTickCount() - began > 4)
      break;
    if (!pointerOk(current) || current == previous)
      break;
    previous = current;
    ++visited;
    uint32_t type = 0, next = 0, fields = 0;
    uint64_t guid = 0;
    if (!readMem(uintptr_t(current) + 0x14, type) ||
        !readMem(uintptr_t(current) + 0x30, guid) ||
        !readMem(uintptr_t(current) + 0x3C, next))
      break;
    const uint32_t object = current;
    current = next;
    if (!readMem(uintptr_t(object) + 8, fields) || !pointerOk(fields))
      continue;
    if (type == 4 && guid == playerGuid) {
      uint32_t faction = 0;
      MobBackVec3 pos{};
      float facing = 0;
      uint64_t transport = 0;
      if (readMem(uintptr_t(object) + 0x790, transport) && !transport &&
          readMem(uintptr_t(object) + 0x798, pos) &&
          readMem(uintptr_t(object) + 0x7A8, facing) &&
          readMem(uintptr_t(fields) + 0xDC, faction) && faction) {
        cachedPlayerPos = pos;
        cachedPlayerFaction = faction;
        cachedPlayerFactionValid = true;
        cachedPlayerValid = true;
      }
      continue;
    }
    if (type != 3 || cachedMobCount >= kMobBackMaxMobs)
      continue;
    MobBackUnit unit;
    unit.guid = guid;
    unit.type = 3;
    uint64_t transport = 0;
    uint64_t descriptorGuid = 0;
    if (!readMem(uintptr_t(fields), descriptorGuid) || descriptorGuid != guid)
      continue;
    if (!readMem(uintptr_t(object) + 0x790, transport) || transport)
      continue;
    if (!readMem(uintptr_t(object) + 0x798, unit.position) ||
        !readMem(uintptr_t(object) + 0x7A8, unit.facing))
      continue;
    unit.positioned = mobBackFinite(unit.position.x) &&
                      mobBackFinite(unit.position.y) &&
                      mobBackFinite(unit.position.z) &&
                      mobBackFinite(unit.facing);
    uint32_t health = 0, faction = 0, flags = 0, dyn = 0, npc = 0;
    uint64_t summoned = 0;
    float reach = 0, bound = 0;
    if (readMem(uintptr_t(fields) + 0x60, health) &&
        readMem(uintptr_t(fields) + 0xDC, faction) &&
        readMem(uintptr_t(fields) + 0xEC, flags) &&
        readMem(uintptr_t(fields) + 0x13C, dyn) &&
        readMem(uintptr_t(fields) + 0x38, summoned) &&
        readMem(uintptr_t(fields) + 0x148, npc)) {
      unit.health = health;
      unit.faction = faction;
      unit.npcFlags = npc;
      unit.dynamicFlags = dyn;
      unit.summonedBy = summoned;
      unit.unitMetaValid = true;
      (void)flags;
    }
    if (readMem(uintptr_t(fields) + 0x108, reach) && mobBackFinite(reach) &&
        reach > 0.f && reach < 50.f)
      unit.combatReach = reach;
    if (readMem(uintptr_t(fields) + 0x104, bound) && mobBackFinite(bound) &&
        bound > 0.f && bound < 30.f)
      unit.boundingRadius = bound;
    cachedMobs[cachedMobCount++] = unit;
  }
  return cachedPlayerValid;
}

inline void pushScreen(ScreenVertex *verts, int &count, int cap, float x, float y,
                       D3DCOLOR color) {
  if (count >= cap)
    return;
  verts[count].x = x;
  verts[count].y = y;
  verts[count].z = 0.f;
  verts[count].rhw = 1.f;
  verts[count].color = color;
  ++count;
}

inline void emitTriangle(const MobBackCamera &cam, int width, int height,
                         MobBackVec3 a, MobBackVec3 b, MobBackVec3 c,
                         ScreenVertex *fill, int &fillCount, D3DCOLOR color) {
  MobBackVec3 in[3] = {a, b, c};
  MobBackVec3 clipped[4]{};
  const int n = clipTriangleNearCamera(cam, in, clipped);
  if (n < 3)
    return;
  MobBackScreen proj[4]{};
  for (int i = 0; i < n; ++i) {
    if (!projectClippedPoint(cam, clipped[i], width, height, proj[i]))
      return;
  }
  for (int i = 1; i + 1 < n; ++i) {
    pushScreen(fill, fillCount, kMaxFillVerts, proj[0].x, proj[0].y, color);
    pushScreen(fill, fillCount, kMaxFillVerts, proj[i].x, proj[i].y, color);
    pushScreen(fill, fillCount, kMaxFillVerts, proj[i + 1].x, proj[i + 1].y,
               color);
  }
}

inline void emitLine(const MobBackCamera &cam, int width, int height,
                     MobBackVec3 a, MobBackVec3 b, ScreenVertex *lines,
                     int &lineCount, D3DCOLOR color) {
  MobBackVec3 ca{}, cb{};
  if (!clipSegmentNearCamera(cam, a, b, ca, cb))
    return;
  MobBackScreen pa{}, pb{};
  if (!projectClippedPoint(cam, ca, width, height, pa) ||
      !projectClippedPoint(cam, cb, width, height, pb))
    return;
  pushScreen(lines, lineCount, kMaxLineVerts, pa.x, pa.y, color);
  pushScreen(lines, lineCount, kMaxLineVerts, pb.x, pb.y, color);
}

inline void drawOverlay(IDirect3DDevice9 *dev, MobBackShared *ipc) {
  if (!dev || !ipc || !mobBackRead(ipc->overlayWanted) || !mobBackRead(ipc->run))
    return;
  if (!backBufferTarget(dev))
    return;
  const DWORD now = GetTickCount();
  if (!lastScanAt || now - lastScanAt >= 50)
    scanUnits();
  lastScanAt = now;
  if (!cachedPlayerValid)
    return;
  MobBackCamera cam;
  if (!readCamera(cam))
    return;
  RECT client{};
  if (!windowSlot || !GetClientRect(windowSlot, &client))
    return;
  const int width = client.right - client.left;
  const int height = client.bottom - client.top;
  if (width < 64 || height < 64)
    return;

  const bool targetOnly = mobBackRead(ipc->targetOnly) != 0;
  const float range = clampRangeYards(float(mobBackRead(ipc->rangeYards)));
  const float arcDegrees = clampArcDegrees(float(mobBackRead(ipc->arcDegrees)));
  const D3DCOLOR fill = D3DCOLOR_ARGB(88, 210, 24, 24);
  const D3DCOLOR line = D3DCOLOR_ARGB(230, 255, 48, 48);

  ScreenVertex fillVerts[kMaxFillVerts];
  ScreenVertex lineVerts[kMaxLineVerts];
  int fillCount = 0, lineCount = 0, drawn = 0;

  for (int i = 0; i < cachedMobCount; ++i) {
    const MobBackUnit &unit = cachedMobs[i];
    if (!shouldHighlightMob(unit, cachedPlayerFaction, cachedPlayerFactionValid,
                            cachedPlayerGuid, cachedPlayerPos, cachedTargetGuid,
                            targetOnly, range))
      continue;
    const MobBackArc arc = makeRearArc(unit.facing, unit.combatReach,
                                       unit.boundingRadius, arcDegrees);
    const int segments = arcSegmentCount(arc.spanRadians);
    MobBackVec3 inner[kMobBackMaxSegments + 1];
    MobBackVec3 outer[kMobBackMaxSegments + 1];
    for (int s = 0; s <= segments; ++s) {
      const float t = float(s) / float(segments);
      const float angle = arc.startAngle + arc.spanRadians * t;
      inner[s] = pointOnArc(unit.position, angle, arc.innerRadius);
      outer[s] = pointOnArc(unit.position, angle, arc.outerRadius);
    }
    for (int s = 0; s < segments; ++s) {
      emitTriangle(cam, width, height, inner[s], outer[s], outer[s + 1],
                   fillVerts, fillCount, fill);
      emitTriangle(cam, width, height, inner[s], outer[s + 1], inner[s + 1],
                   fillVerts, fillCount, fill);
      emitLine(cam, width, height, outer[s], outer[s + 1], lineVerts, lineCount,
               line);
      emitLine(cam, width, height, inner[s], inner[s + 1], lineVerts, lineCount,
               line);
    }
    emitLine(cam, width, height, inner[0], outer[0], lineVerts, lineCount, line);
    emitLine(cam, width, height, inner[segments], outer[segments], lineVerts,
             lineCount, line);
    ++drawn;
  }
  mobBackWrite(ipc->mobsDrawn, drawn);
  if (fillCount < 3 && lineCount < 2)
    return;

  SavedState saved{};
  captureState(dev, saved);
  D3DMATRIX identity{};
  identity._11 = identity._22 = identity._33 = identity._44 = 1.f;
  D3DVIEWPORT9 viewport = saved.viewport;
  viewport.X = 0;
  viewport.Y = 0;
  viewport.Width = DWORD(width);
  viewport.Height = DWORD(height);
  viewport.MinZ = 0.f;
  viewport.MaxZ = 1.f;
  dev->SetViewport(&viewport);
  dev->SetTransform(D3DTS_WORLD, &identity);
  dev->SetTransform(D3DTS_VIEW, &identity);
  dev->SetTransform(D3DTS_PROJECTION, &identity);
  dev->SetRenderState(D3DRS_ZENABLE, FALSE);
  dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
  dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  dev->SetRenderState(D3DRS_LIGHTING, FALSE);
  dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
  dev->SetTexture(0, nullptr);
  dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
  dev->SetVertexShader(nullptr);
  dev->SetPixelShader(nullptr);
  if (fillCount >= 3)
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(fillCount / 3), fillVerts,
                         sizeof(ScreenVertex));
  if (lineCount >= 2)
    dev->DrawPrimitiveUP(D3DPT_LINELIST, UINT(lineCount / 2), lineVerts,
                         sizeof(ScreenVertex));
  restoreState(dev, saved);
}

inline HRESULT STDMETHODCALLTYPE hookEndScene(IDirect3DDevice9 *dev) {
  MobBackShared *ipc = ipcSlot;
  if (ipc)
    InterlockedIncrement(reinterpret_cast<volatile LONG *>(&ipc->heartbeat));
  if (dev && ipc && mobBackRead(ipc->run))
    drawOverlay(dev, ipc);
  return originalEndScene ? originalEndScene(dev) : D3D_OK;
}

inline bool hookDevice(MobBackShared *ipc, IDirect3DDevice9 *found) {
  device = found;
  std::memcpy(&vtable, static_cast<const void *>(device), sizeof(vtable));
  originalEndScene = reinterpret_cast<EndSceneFn>(vtable[42]);
  DWORD old = 0;
  if (!VirtualProtect(&vtable[42], sizeof(void *), PAGE_READWRITE, &old)) {
    setStatus(ipc, 4, "EndScene vtable protect failed");
    device = nullptr;
    return false;
  }
  vtable[42] = reinterpret_cast<void *>(&hookEndScene);
  DWORD ignored = 0;
  VirtualProtect(&vtable[42], sizeof(void *), old, &ignored);
  hooked = true;
  setStatus(ipc, 1, "EndScene hook installed");
  return true;
}

inline DWORD WINAPI discoverWorker(void *) {
  MobBackShared *ipc = ipcSlot;
  IDirect3DDevice9 *found = deviceFromClient(windowSlot);
  if (found && ipc && mobBackRead(ipc->run) && hookDevice(ipc, found)) {
    InterlockedExchange(&discoverBusy, 0);
    return 0;
  }
  ++discoverFailures;
  nextDiscoverAt = GetTickCount() + 400;
  setStatus(ipc, 3, "D3D9 device not verified yet");
  InterlockedExchange(&discoverBusy, 0);
  return 0;
}

inline void requestDiscover(MobBackShared *ipc, HWND window) {
  if (!ipc || hooked)
    return;
  if (!mobBackRead(ipc->attachSig)) {
    setStatus(ipc, 2, "client signature mismatch; overlay skipped");
    return;
  }
  const DWORD now = GetTickCount();
  if (nextDiscoverAt && now < nextDiscoverAt)
    return;
  if (InterlockedCompareExchange(&discoverBusy, 1, 0) != 0)
    return;
  ipcSlot = ipc;
  windowSlot = window;
  if (discoverThread) {
    CloseHandle(discoverThread);
    discoverThread = nullptr;
  }
  discoverThread = CreateThread(nullptr, 0, discoverWorker, nullptr, 0, nullptr);
  if (!discoverThread) {
    InterlockedExchange(&discoverBusy, 0);
    setStatus(ipc, 3, "device discovery thread failed");
  }
}

inline void uninstall(MobBackShared *ipc) {
  if (discoverThread) {
    WaitForSingleObject(discoverThread, 1000);
    CloseHandle(discoverThread);
    discoverThread = nullptr;
  }
  if (hooked && vtable && originalEndScene) {
    DWORD old = 0;
    if (VirtualProtect(&vtable[42], sizeof(void *), PAGE_READWRITE, &old)) {
      if (vtable[42] == reinterpret_cast<void *>(&hookEndScene))
        vtable[42] = reinterpret_cast<void *>(originalEndScene);
      DWORD ignored = 0;
      VirtualProtect(&vtable[42], sizeof(void *), old, &ignored);
    }
  }
  hooked = false;
  device = nullptr;
  vtable = nullptr;
  originalEndScene = nullptr;
  cameraChainOk = false;
  discoverFailures = 0;
  nextDiscoverAt = 0;
  cachedMobCount = 0;
  lastScanAt = 0;
  setStatus(ipc, 0, "overlay unhooked");
}
} // namespace mobbackdraw
