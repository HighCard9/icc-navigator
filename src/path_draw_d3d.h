// SPDX-License-Identifier: CPAL-1.0
// The contents of this file are subject to the Common Public Attribution License Version 1.0
// (the "License"); you may not use this file except in compliance with the License. You may
// obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
// The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
// been added to cover use of software over a computer network and provide for limited
// attribution for the Original Developer. In addition, Exhibit A has been modified to be
// consistent with Exhibit B.
// Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
// ANY KIND, either express or implied. See the License for the specific language governing
// rights and limitations under the License.
// The Original Code is ICC Navigator and RouteForge, including their original build scripts and
// tests.
// The Initial Developer and Original Developer is HighCard9.
// All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
#pragma once
#include "bridge_protocol.h"
#include <d3d9.h>
#include <cmath>
#include <cstring>

// In-process EndScene drawer. Discovery is rare and off the game thread.
// Per-frame work saves only the state this drawer changes.
namespace pathdraw {
using EndSceneFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *);

// Published 12340 globals, confirmed by the DrakeFish/OwnedCore dump:
// gx device pointer at 0xC5DF88, IDirect3DDevice9* at +0x397C.
constexpr uintptr_t kGxDevicePtr = 0xC5DF88;
constexpr uintptr_t kGxDeviceOffset = 0x397C;
constexpr float kCullYards = 150.f;
constexpr int kMaxDrawVerts = 256;

inline IDirect3DDevice9 *device = nullptr;
inline void **vtable = nullptr;
inline EndSceneFn originalEndScene = nullptr;
inline bool hooked = false;
inline BridgeShared *ipcSlot = nullptr;
inline HWND windowSlot = nullptr;
inline char status[96] = "path draw idle";

inline int discoverFailures = 0;
inline DWORD nextDiscoverAt = 0;
inline volatile LONG discoverBusy = 0;
inline HANDLE discoverThread = nullptr;
inline DWORD discoveryMs = 0;

inline uint32_t cachedWorld = 0, cachedCamera = 0;
inline bool cameraChainOk = false;

inline LARGE_INTEGER qpcFreq{};
inline uint64_t hookUsTotal = 0, hookSamples = 0, hookUsMax = 0;
inline LONG endSceneWindow = 0, framesWindow = 0;
inline DWORD rateWindowAt = 0;

struct SavedState {
  D3DMATRIX world{}, view{}, proj{};
  DWORD zenable = 0, zwrite = 0, alpha = 0, src = 0, dst = 0, lighting = 0;
  DWORD cull = 0, fog = 0, depthBias = 0, slopeBias = 0;
  IDirect3DBaseTexture9 *texture = nullptr;
  DWORD fvf = 0;
  IDirect3DVertexShader9 *vs = nullptr;
  IDirect3DPixelShader9 *ps = nullptr;
};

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
  if (gx < 0x10000 || !readable(reinterpret_cast<void *>(uintptr_t(gx) + kGxDeviceOffset), 4))
    return nullptr;
  uint32_t raw = 0;
  std::memcpy(&raw, reinterpret_cast<void *>(uintptr_t(gx) + kGxDeviceOffset), 4);
  auto *candidate = reinterpret_cast<IDirect3DDevice9 *>(uintptr_t(raw));
  if (!looksLikeDevice(candidate, window))
    return nullptr;
  return candidate;
}

inline IDirect3DDevice9 *scanDevice(HWND window, DWORD budgetMs) {
  const DWORD began = GetTickCount();
  IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
  if (!d3d)
    return nullptr;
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
        probe)
      std::memcpy(&wantTable, static_cast<const void *>(probe), sizeof(wantTable));
  }
  if (probe)
    probe->Release();
  if (dummy)
    DestroyWindow(dummy);
  d3d->Release();
  if (!wantTable)
    return nullptr;

  SYSTEM_INFO sys{};
  GetSystemInfo(&sys);
  auto *cursor = static_cast<unsigned char *>(sys.lpMinimumApplicationAddress);
  auto *limit = static_cast<unsigned char *>(sys.lpMaximumApplicationAddress);
  IDirect3DDevice9 *found = nullptr;
  while (cursor < limit) {
    if (GetTickCount() - began >= budgetMs)
      break;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(cursor, &info, sizeof(info)))
      break;
    const bool usable =
        info.State == MEM_COMMIT &&
        (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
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
  dev->GetRenderState(D3DRS_DEPTHBIAS, &s.depthBias);
  dev->GetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, &s.slopeBias);
  dev->GetTexture(0, &s.texture);
  dev->GetFVF(&s.fvf);
  dev->GetVertexShader(&s.vs);
  dev->GetPixelShader(&s.ps);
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
  dev->SetRenderState(D3DRS_DEPTHBIAS, s.depthBias);
  dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, s.slopeBias);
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
}

inline void drawRoute(IDirect3DDevice9 *dev, BridgeShared *ipc) {
  if (!dev || !ipc || !bridgeRead(ipc->pathDrawWanted))
    return;
  if (!backBufferTarget(dev))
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

  float eye[3]{}, forward[3]{}, left[3]{}, up[3]{}, fov = 0, aspect = 0,
                                                   nearClip = 0.2f;
  const bool haveCam = readCamera(eye, forward, left, up, fov, aspect, nearClip);
  Vertex verts[kMaxDrawVerts];
  int drawn = 0;
  bool anyVisible = false;
  for (LONG i = 0; i < count && drawn < kMaxDrawVerts; ++i) {
    if (!pathRoutePointFinite(local[i]))
      return;
    if (haveCam) {
      const float dx = local[i].x - eye[0], dy = local[i].y - eye[1],
                  dz = local[i].z - eye[2];
      if (dx * dx + dy * dy + dz * dz > kCullYards * kCullYards)
        continue;
    }
    anyVisible = true;
    verts[drawn].x = local[i].x;
    verts[drawn].y = local[i].y;
    verts[drawn].z = local[i].z + 0.15f;
    verts[drawn].color = colorFor(local[i].kind);
    ++drawn;
  }
  // Back buffer is redrawn every frame, so visible routes are drawn every
  // frame. Nothing visible means nothing to draw.
  if (!anyVisible || drawn < 2)
    return;

  SavedState saved{};
  captureState(dev, saved);
  D3DMATRIX view{}, proj{};
  if (haveCam) {
    buildView(eye, forward, left, up, view);
    buildProj(fov, aspect, nearClip > 0.05f ? nearClip : 0.2f, proj);
  } else {
    view = saved.view;
    proj = saved.proj;
  }
  D3DMATRIX identity{};
  identity._11 = identity._22 = identity._33 = identity._44 = 1.f;
  const float bias = -0.0002f;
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
  dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
  dev->SetRenderState(D3DRS_DEPTHBIAS, *reinterpret_cast<const DWORD *>(&bias));
  dev->SetTexture(0, nullptr);
  dev->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
  dev->SetVertexShader(nullptr);
  dev->SetPixelShader(nullptr);
  const HRESULT drawnHr =
      dev->DrawPrimitiveUP(D3DPT_LINESTRIP, UINT(drawn - 1), verts, sizeof(Vertex));
  restoreState(dev, saved);
  if (FAILED(drawnHr)) {
    dev->TestCooperativeLevel();
    return;
  }
  InterlockedIncrement(&ipc->pathFrames);
  ++framesWindow;
}

inline void publishTelemetry(BridgeShared *ipc) {
  if (!ipc)
    return;
  const DWORD now = GetTickCount();
  if (!rateWindowAt)
    rateWindowAt = now;
  if (now - rateWindowAt >= 1000) {
    InterlockedExchange(&ipc->pathEndScenePerSec, endSceneWindow);
    InterlockedExchange(&ipc->pathFramesPerSec, framesWindow);
    endSceneWindow = framesWindow = 0;
    rateWindowAt = now;
  }
  InterlockedExchange(&ipc->pathDiscoveryMs, LONG(discoveryMs));
  InterlockedExchange(&ipc->pathInstallFailures, discoverFailures);
  const LONG avg = hookSamples ? LONG(hookUsTotal / hookSamples) : 0;
  InterlockedExchange(&ipc->pathHookAvgUs, avg);
  InterlockedExchange(&ipc->pathHookMaxUs, LONG(hookUsMax));
}

inline HRESULT STDMETHODCALLTYPE hookEndScene(IDirect3DDevice9 *dev) {
  LARGE_INTEGER start{}, end{};
  if (!qpcFreq.QuadPart)
    QueryPerformanceFrequency(&qpcFreq);
  QueryPerformanceCounter(&start);
  ++endSceneWindow;
  BridgeShared *ipc = ipcSlot;
  if (dev && ipc)
    drawRoute(dev, ipc);
  const HRESULT hr = originalEndScene ? originalEndScene(dev) : D3D_OK;
  QueryPerformanceCounter(&end);
  if (qpcFreq.QuadPart) {
    const uint64_t us =
        uint64_t(end.QuadPart - start.QuadPart) * 1000000ull /
        uint64_t(qpcFreq.QuadPart);
    hookUsTotal += us;
    ++hookSamples;
    if (us > hookUsMax)
      hookUsMax = us;
  }
  return hr;
}

inline bool hookDevice(BridgeShared *ipc, IDirect3DDevice9 *found) {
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
  InterlockedExchange(&ipc->pathDevice,
                      LONG(reinterpret_cast<uintptr_t>(device)));
  setStatus(ipc, 1, "EndScene hook installed");
  return true;
}

inline DWORD WINAPI discoverWorker(void *) {
  BridgeShared *ipc = ipcSlot;
  const DWORD began = GetTickCount();
  IDirect3DDevice9 *found = deviceFromClient(windowSlot);
  if (!found)
    found = scanDevice(windowSlot, 8);
  discoveryMs = GetTickCount() - began;
  if (ipc)
    InterlockedIncrement(&ipc->pathInstallAttempts);
  if (found && ipc && bridgeRead(ipc->pathDrawWanted) && hookDevice(ipc, found)) {
    // Harvest stays on the pulse path; discovery never runs there.
  } else {
    ++discoverFailures;
    if (ipc)
      InterlockedExchange(&ipc->pathInstallFailures, discoverFailures);
    if (pathDiscoverStopped(discoverFailures))
      setStatus(ipc, 3, "device discovery stopped; use overlay fallback");
    else {
      nextDiscoverAt = GetTickCount() + pathDiscoverDelayMs(discoverFailures);
      setStatus(ipc, 3, "device not verified; retry scheduled");
    }
  }
  InterlockedExchange(&discoverBusy, 0);
  return 0;
}

inline void requestDiscover(BridgeShared *ipc, HWND window) {
  if (!ipc || hooked || pathDiscoverStopped(discoverFailures))
    return;
  if (!bridgeRead(ipc->attachSig)) {
    setStatus(ipc, 2, "client signature mismatch; path hook skipped");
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

inline void uninstall(BridgeShared *ipc) {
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
  setStatus(ipc, 0, "path draw unhooked");
}
} // namespace pathdraw
