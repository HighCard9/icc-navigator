#pragma once
#include "bridge_protocol.h"
#include <d3d9.h>
#include <cmath>
#include <cstring>

// In-process EndScene drawer. All entry points fail closed: a missing device,
// bad vtable, or lost renderer leaves the game untouched.
namespace pathdraw {
using EndSceneFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *);

inline IDirect3DDevice9 *device = nullptr;
inline void **vtable = nullptr;
inline EndSceneFn originalEndScene = nullptr;
inline IDirect3DStateBlock9 *stateBlock = nullptr;
inline bool hooked = false;
inline BridgeShared *ipcSlot = nullptr;
inline char status[96] = "path draw idle";

inline void setStatus(BridgeShared *ipc, LONG code, const char *text) {
  std::strncpy(status, text, sizeof(status) - 1);
  status[sizeof(status) - 1] = 0;
  if (ipc)
    InterlockedExchange(&ipc->pathHookStatus, code);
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
  if (!readable(endScene, 8))
    return false;
  MEMORY_BASIC_INFORMATION info{};
  if (!VirtualQuery(endScene, &info, sizeof(info)) ||
      info.AllocationBase != d3d)
    return false;
  D3DDEVICE_CREATION_PARAMETERS created{};
  if (FAILED(candidate->GetCreationParameters(&created)))
    return false;
  if (window && created.hFocusWindow && created.hFocusWindow != window)
    return false;
  return true;
}

inline IDirect3DDevice9 *findDevice(HWND window) {
  // Dummy device gives a verified IDirect3DDevice9 vtable for this process's
  // d3d9.dll. The live WoW device shares that vtable.
  IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
  if (!d3d) {
    std::strncpy(status, "Direct3DCreate9 failed", sizeof(status) - 1);
    return nullptr;
  }
  WNDCLASSW wc{};
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"ICCPathDummy";
  RegisterClassW(&wc);
  HWND dummy = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 32, 32,
                             nullptr, nullptr, wc.hInstance, nullptr);
  IDirect3DDevice9 *probe = nullptr;
  void *wantTable = nullptr;
  if (dummy) {
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = dummy;
    if (SUCCEEDED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, dummy,
                                    D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                                    &probe)) &&
        probe) {
      std::memcpy(&wantTable, static_cast<const void *>(probe),
                  sizeof(wantTable));
    }
  }
  if (probe)
    probe->Release();
  if (dummy)
    DestroyWindow(dummy);
  d3d->Release();
  if (!wantTable) {
    std::strncpy(status, "dummy D3D9 device failed", sizeof(status) - 1);
    return nullptr;
  }

  SYSTEM_INFO sys{};
  GetSystemInfo(&sys);
  auto *cursor = static_cast<unsigned char *>(sys.lpMinimumApplicationAddress);
  auto *limit = static_cast<unsigned char *>(sys.lpMaximumApplicationAddress);
  IDirect3DDevice9 *found = nullptr;
  while (cursor < limit) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(cursor, &info, sizeof(info)))
      break;
    const bool usable =
        info.State == MEM_COMMIT &&
        (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE |
                         PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY)) &&
        !(info.Protect & PAGE_GUARD);
    if (usable && info.RegionSize >= sizeof(void *)) {
      auto *base = static_cast<unsigned char *>(info.BaseAddress);
      const size_t last = info.RegionSize - sizeof(void *);
      for (size_t off = 0; off <= last; off += sizeof(void *)) {
        void *maybe = nullptr;
        std::memcpy(&maybe, base + off, sizeof(maybe));
        if (maybe != wantTable)
          continue;
        auto *candidate = reinterpret_cast<IDirect3DDevice9 *>(base + off);
        if (looksLikeDevice(candidate, window)) {
          found = candidate;
          break;
        }
      }
    }
    cursor = static_cast<unsigned char *>(info.BaseAddress) + info.RegionSize;
    if (found)
      break;
  }
  if (!found)
    std::strncpy(status, "WoW D3D9 device not found", sizeof(status) - 1);
  return found;
}

inline bool readCamera(float eye[3], float forward[3], float left[3],
                       float up[3], float &fov, float &aspect, float &nearClip) {
  auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
  if (!base)
    return false;
  uint32_t world = 0, camera = 0;
  std::memcpy(&world, base + 0x77436c, 4);
  if (world < 0x10000)
    return false;
  if (!readable(reinterpret_cast<void *>(uintptr_t(world) + 0x7e20), 4))
    return false;
  std::memcpy(&camera, reinterpret_cast<void *>(uintptr_t(world) + 0x7e20), 4);
  if (!readable(reinterpret_cast<void *>(uintptr_t(camera)), 0x48))
    return false;
  auto *block = reinterpret_cast<unsigned char *>(uintptr_t(camera));
  std::memcpy(eye, block + 8, 12);
  std::memcpy(forward, block + 0x14, 12);
  std::memcpy(left, block + 0x20, 12);
  std::memcpy(up, block + 0x2c, 12);
  std::memcpy(&nearClip, block + 0x38, 4);
  std::memcpy(&fov, block + 0x40, 4);
  std::memcpy(&aspect, block + 0x44, 4);
  return std::isfinite(eye[0]) && std::isfinite(fov) && fov > 0.1f &&
         fov < 3.1f && aspect > 0.3f && aspect < 6.f;
}

inline void buildView(const float eye[3], const float forward[3],
                      const float left[3], const float up[3], D3DMATRIX &view) {
  const float right[3] = {-left[0], -left[1], -left[2]};
  view = {};
  view._11 = right[0];
  view._21 = right[1];
  view._31 = right[2];
  view._12 = up[0];
  view._22 = up[1];
  view._32 = up[2];
  view._13 = forward[0];
  view._23 = forward[1];
  view._33 = forward[2];
  view._41 = -(right[0] * eye[0] + right[1] * eye[1] + right[2] * eye[2]);
  view._42 = -(up[0] * eye[0] + up[1] * eye[1] + up[2] * eye[2]);
  view._43 =
      -(forward[0] * eye[0] + forward[1] * eye[1] + forward[2] * eye[2]);
  view._44 = 1.f;
}

inline void buildProj(float fov, float aspect, float nearClip, D3DMATRIX &proj) {
  const float fovY = fov * 0.6f;
  const float yScale = 1.f / std::tan(fovY * 0.5f);
  const float xScale = yScale / aspect;
  const float farClip = 1200.f;
  proj = {};
  proj._11 = xScale;
  proj._22 = yScale;
  proj._33 = farClip / (farClip - nearClip);
  proj._34 = 1.f;
  proj._43 = -nearClip * farClip / (farClip - nearClip);
}

struct Vertex {
  float x, y, z;
  D3DCOLOR color;
};

inline D3DCOLOR colorFor(uint32_t kind) {
  if (kind == PathRouteLoop)
    return D3DCOLOR_ARGB(220, 80, 210, 255);
  if (kind == PathRouteNode)
    return D3DCOLOR_ARGB(240, 255, 190, 70);
  if (kind == PathRouteHarvest)
    return D3DCOLOR_ARGB(240, 255, 90, 90);
  return D3DCOLOR_ARGB(240, 110, 255, 161);
}

inline void drawRoute(IDirect3DDevice9 *dev, BridgeShared *ipc) {
  if (!dev || !ipc || !bridgeRead(ipc->pathDrawWanted))
    return;
  if (bridgeRead(ipc->pathRouteVersion) != LONG(kPathRouteVersion))
    return;
  const LONG seq1 = bridgeRead(ipc->pathRouteSeq);
  if (seq1 & 1)
    return;
  const LONG count = bridgeRead(ipc->pathRouteCount);
  if (count < 2 || count > kPathRouteMaxPoints)
    return;
  PathRoutePoint local[kPathRouteMaxPoints];
  std::memcpy(local, ipc->pathPoints, sizeof(PathRoutePoint) * size_t(count));
  if (bridgeRead(ipc->pathRouteSeq) != seq1)
    return;
  for (LONG i = 0; i < count; ++i)
    if (!pathRoutePointFinite(local[i]))
      return;

  if (FAILED(dev->TestCooperativeLevel()))
    return;
  if (!stateBlock && FAILED(dev->CreateStateBlock(D3DSBT_ALL, &stateBlock)))
    return;
  if (FAILED(stateBlock->Capture()))
    return;

  float eye[3], forward[3], left[3], up[3], fov = 0, aspect = 0, nearClip = 0.2f;
  D3DMATRIX view{}, proj{};
  if (readCamera(eye, forward, left, up, fov, aspect, nearClip)) {
    buildView(eye, forward, left, up, view);
    buildProj(fov, aspect, nearClip > 0.05f ? nearClip : 0.2f, proj);
  } else if (FAILED(dev->GetTransform(D3DTS_VIEW, &view)) ||
             FAILED(dev->GetTransform(D3DTS_PROJECTION, &proj))) {
    stateBlock->Apply();
    return;
  }

  D3DMATRIX identity{};
  identity._11 = identity._22 = identity._33 = identity._44 = 1.f;
  dev->SetTransform(D3DTS_WORLD, &identity);
  dev->SetTransform(D3DTS_VIEW, &view);
  dev->SetTransform(D3DTS_PROJECTION, &proj);
  dev->SetRenderState(D3DRS_ZENABLE, TRUE);
  dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
  dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  dev->SetRenderState(D3DRS_LIGHTING, FALSE);
  dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
  dev->SetRenderState(D3DRS_DEPTHBIAS, 0); 
  const float bias = -0.0002f;
  dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
  dev->SetRenderState(D3DRS_DEPTHBIAS, *reinterpret_cast<const DWORD *>(&bias));
  dev->SetTexture(0, nullptr);
  dev->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
  dev->SetVertexShader(nullptr);
  dev->SetPixelShader(nullptr);

  Vertex verts[kPathRouteMaxPoints];
  LONG start = 0;
  while (start + 1 < count) {
    LONG end = start + 1;
    while (end < count && local[end].kind == local[start].kind)
      ++end;
    const LONG n = end - start;
    if (n >= 2) {
      for (LONG i = 0; i < n; ++i) {
        verts[i].x = local[start + i].x;
        verts[i].y = local[start + i].y;
        verts[i].z = local[start + i].z + 0.15f;
        verts[i].color = colorFor(local[start + i].kind);
      }
      dev->DrawPrimitiveUP(D3DPT_LINESTRIP, UINT(n - 1), verts, sizeof(Vertex));
    }
    start = end > start + 1 ? end - 1 : end;
    if (end >= count)
      break;
  }
  stateBlock->Apply();
  InterlockedIncrement(&ipc->pathFrames);
}

inline HRESULT STDMETHODCALLTYPE hookEndScene(IDirect3DDevice9 *dev) {
  BridgeShared *ipc = ipcSlot;
  if (dev && ipc)
    drawRoute(dev, ipc);
  return originalEndScene ? originalEndScene(dev) : D3D_OK;
}

inline bool install(BridgeShared *ipc, HWND window) {
  if (hooked)
    return true;
  if (!ipc || !bridgeRead(ipc->attachSig)) {
    setStatus(ipc, 2, "client signature mismatch; path hook skipped");
    return false;
  }
  ipcSlot = ipc;
  device = findDevice(window);
  if (!device) {
    setStatus(ipc, 3, status);
    return false;
  }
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
  InterlockedExchange(&ipc->pathDevice, LONG(reinterpret_cast<uintptr_t>(device)));
  setStatus(ipc, 1, "EndScene hook installed");
  return true;
}

inline void uninstall(BridgeShared *ipc) {
  if (hooked && vtable && originalEndScene) {
    DWORD old = 0;
    if (VirtualProtect(&vtable[42], sizeof(void *), PAGE_READWRITE, &old)) {
      if (vtable[42] == reinterpret_cast<void *>(&hookEndScene))
        vtable[42] = reinterpret_cast<void *>(originalEndScene);
      DWORD ignored = 0;
      VirtualProtect(&vtable[42], sizeof(void *), old, &ignored);
    }
  }
  if (stateBlock) {
    stateBlock->Release();
    stateBlock = nullptr;
  }
  hooked = false;
  device = nullptr;
  vtable = nullptr;
  originalEndScene = nullptr;
  setStatus(ipc, 0, "path draw unhooked");
}
} // namespace pathdraw
