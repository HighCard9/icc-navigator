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
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "client_state.h"
#include "nearby_objects.h"
#include "world_to_screen.h"
#include <future>
#include <memory>
#include <string>
#include <tlhelp32.h>
#include <vector>

struct ProcessChoice {
  DWORD pid;
  std::wstring label;
};
inline std::vector<ProcessChoice> findWowProcesses() {
  std::vector<ProcessChoice> out;
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE)
    return out;
  PROCESSENTRY32W p{};
  p.dwSize = sizeof(p);
  if (Process32FirstW(snapshot, &p))
    do {
      if (_wcsicmp(p.szExeFile, L"Wow.exe") == 0)
        out.push_back({p.th32ProcessID,
                       L"Wow.exe  |  PID " + std::to_wstring(p.th32ProcessID)});
    } while (Process32NextW(snapshot, &p));
  CloseHandle(snapshot);
  return out;
}
class WowClient {
public:
  DWORD pid = 0;
  HANDLE process = nullptr;
  uint32_t base = 0, cached = 0;
  std::wstring name = L"Character";
  ClientState state;
  CameraState camera;
  std::future<NearbySnapshot> nearbyJob;
  ~WowClient() {
    if (nearbyJob.valid())
      nearbyJob.wait();
    if (process)
      CloseHandle(process);
  }
  bool attach(DWORD selected, std::wstring &error) {
    pid = selected;
    // No write, thread creation, injection or debug privilege is requested.
    process = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION,
                          FALSE, pid);
    if (!process) {
      error = L"Could not open this client for reading (Windows error " +
              std::to_wstring(GetLastError()) +
              L"). Run WoW and this app at the same privilege level.";
      return false;
    }
    HANDLE snapshot =
        CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snapshot == INVALID_HANDLE_VALUE) {
      error = L"Could not enumerate the client module.";
      return false;
    }
    MODULEENTRY32W mod{};
    mod.dwSize = sizeof(mod);
    bool ok = Module32FirstW(snapshot, &mod);
    CloseHandle(snapshot);
    if (!ok || reinterpret_cast<uintptr_t>(mod.modBaseAddr) > UINT32_MAX) {
      error = L"Only the 32-bit 3.3.5a client is supported.";
      return false;
    }
    base = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(mod.modBaseAddr));
    DWORD unused = 0;
    DWORD size = GetFileVersionInfoSizeW(mod.szExePath, &unused);
    std::vector<unsigned char> bytes(size);
    VS_FIXEDFILEINFO *info = nullptr;
    UINT infoSize = 0;
    if (!size || !GetFileVersionInfoW(mod.szExePath, 0, size, bytes.data()) ||
        !VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void **>(&info),
                        &infoSize) ||
        infoSize < sizeof(*info)) {
      error = L"The client version resource could not be verified. Attachment "
              L"was stopped.";
      return false;
    }
    auto match = [](DWORD hi, DWORD lo) {
      return HIWORD(hi) == 3 && LOWORD(hi) == 3 && HIWORD(lo) == 5 &&
             LOWORD(lo) == 12340;
    };
    if (!match(info->dwFileVersionMS, info->dwFileVersionLS) &&
        !match(info->dwProductVersionMS, info->dwProductVersionLS)) {
      error = L"Unsupported client version. This build requires 3.3.5.12340.";
      return false;
    }
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS32 nt{};
    if (!read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew > 0x100000 ||
        !read(base + dos.e_lfanew, &nt, sizeof(nt)) ||
        nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
      error = L"Client PE architecture validation failed.";
      return false;
    }
    poll();
    return true;
  }
  bool read(uint32_t address, void *output, size_t count) {
    if (address < 0x10000 || uint64_t(address) + count > 0x100000000ull)
      return false;
    SIZE_T got = 0;
    return ReadProcessMemory(
               process,
               reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(address)),
               output, count, &got) &&
           got == count;
  }
  void requestNearby() {
    if (nearbyJob.valid() || !state.valid)
      return;
    auto player = state;
    auto now = GetTickCount64();
    nearbyJob = std::async(std::launch::async, [this, player, now] {
      return readNearbyObjects([&](uint32_t a, void *out,
                                   size_t size) { return read(a, out, size); },
                               base, player, now);
    });
  }
  bool collectNearby(NearbySnapshot &result) {
    if (!nearbyJob.valid() || nearbyJob.wait_for(std::chrono::milliseconds(
                                  0)) != std::future_status::ready)
      return false;
    result = nearbyJob.get();
    return true;
  }
  void poll() {
    DWORD code = 0;
    if (!GetExitCodeProcess(process, &code) || code != STILL_ACTIVE) {
      state = {};
      camera = {};
      state.message = "Client closed. Detach this entry.";
      cached = 0;
      return;
    }
    state = readClientState(
        [&](uint32_t a, void *out, size_t size) { return read(a, out, size); },
        base, cached);
    readCamera();
    if (state.valid) {
      char text[64]{};
      if (read(base + 0x879d18, text, 63)) {
        text[63] = 0;
        wchar_t wide[128]{};
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide,
                                128) > 1)
          name = wide;
      }
    }
  }
  CameraState readCamera() {
    if (!process || !base) {
      camera = {};
      camera.message = "Camera unavailable (client detached).";
      return camera;
    }
    camera = readCameraState(
        [&](uint32_t a, void *out, size_t size) { return read(a, out, size); },
        base);
    return camera;
  }
};
