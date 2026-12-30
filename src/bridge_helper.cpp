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
#include "bridge_protocol.h"
#include "client_hash.h"
#include <wincrypt.h>
#include <string>

bool verifyClient(HANDLE process) {
  wchar_t path[32768];
  DWORD n = 32768;
  if (!QueryFullProcessImageNameW(process, 0, path, &n))
    return false;
  HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  HCRYPTPROV provider = 0;
  HCRYPTHASH hash = 0;
  bool ok = CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES,
                                 CRYPT_VERIFYCONTEXT) &&
            CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash);
  BYTE buffer[32768], digest[32];
  DWORD count = 0;
  while (ok) {
    if (!ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) {
      ok = false;
      break;
    }
    if (!count)
      break;
    ok = CryptHashData(hash, buffer, count, 0) != FALSE;
  }
  DWORD bytes = sizeof(digest);
  ok = ok && CryptGetHashParam(hash, HP_HASHVAL, digest, &bytes, 0) &&
       bytes == sizeof(digest) && clientHashAllowed(digest);
  if (hash)
    CryptDestroyHash(hash);
  if (provider)
    CryptReleaseContext(provider, 0);
  CloseHandle(file);
  return ok;
}
int wmain(int argc, wchar_t **argv) {
  if (argc != 4)
    return 1;
  DWORD owner = wcstoul(argv[1], nullptr, 10),
        target = wcstoul(argv[2], nullptr, 10),
        nonce = wcstoul(argv[3], nullptr, 10);
  wchar_t name[100];
  bridgeName(name, 100, owner, target);
  HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
  if (!map)
    return 2;
  auto s = static_cast<BridgeShared *>(
      MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(BridgeShared)));
  if (!s || !bridgeValid(*s, owner, target, nonce))
    return 3;
  auto fail = [&](DWORD error) {
    InterlockedExchange(&s->winError, error);
    InterlockedExchange(&s->fault, 4);
    InterlockedExchange(&s->status, 4);
    return 4;
  };
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                               FALSE, target);
  HANDLE controller = OpenProcess(SYNCHRONIZE, FALSE, owner);
  if (!process || !controller)
    return fail(GetLastError());
  InterlockedExchange(&s->attachHost, 1);
  if (!verifyClient(process)) {
    InterlockedExchange(&s->attachHash, 0);
    return fail(ERROR_REVISION_MISMATCH);
  }
  InterlockedExchange(&s->attachHash, 1);
  HWND window = reinterpret_cast<HWND>(uintptr_t(s->window));
  DWORD pid = 0, thread = GetWindowThreadProcessId(window, &pid);
  if (!thread || pid != target)
    return fail(ERROR_INVALID_WINDOW_HANDLE);
  wchar_t dllPath[32768];
  DWORD len = GetModuleFileNameW(nullptr, dllPath, 32768);
  if (!len || len >= 32768)
    return fail(ERROR_BAD_PATHNAME);
  wchar_t *slash = wcsrchr(dllPath, L'\\');
  if (!slash || size_t(slash - dllPath) + 30 >= 32768)
    return fail(ERROR_BAD_PATHNAME);
  wcscpy(slash + 1, L"ICCInput32.dll");
  HMODULE dll = LoadLibraryExW(dllPath, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!dll) {
    InterlockedExchange(&s->attachInject, LONG(GetLastError()));
    return fail(DWORD(bridgeRead(s->attachInject)));
  }
  InterlockedExchange(&s->attachInject, 0);
  InterlockedExchange(&s->attachBase, LONG(reinterpret_cast<uintptr_t>(dll)));
  auto proc = reinterpret_cast<HOOKPROC>(GetProcAddress(dll, "InputHook"));
  if (!proc)
    proc = reinterpret_cast<HOOKPROC>(GetProcAddress(dll, "InputHook@12"));
  if (!proc)
    return fail(ERROR_PROC_NOT_FOUND);
  HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, proc, dll, thread);
  if (!hook) {
    InterlockedExchange(&s->attachIpc, LONG(GetLastError()));
    return fail(DWORD(bridgeRead(s->attachIpc)));
  }
  UINT message = RegisterWindowMessageW(BridgeMessage);
  if (!message || !PostMessageW(window, message, owner, nonce)) {
    UnhookWindowsHookEx(hook);
    return fail(GetLastError());
  }
  DWORD began = GetTickCount();
  for (;;) {
    if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT)
      break;
    if (bridgeRead(s->status) == 4)
      break;
    if (!bridgeRead(s->hookReady) && DWORD(GetTickCount() - began) > 5000) {
      fail(ERROR_TIMEOUT);
      break;
    }
    if (WaitForSingleObject(controller, 0) != WAIT_TIMEOUT)
      InterlockedExchange(&s->run, 0);
    // Wake a low-FPS background client; its own timer performs the input work.
    PostMessageW(window, WM_NULL, 0, 0);
    MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  UnhookWindowsHookEx(hook);
  FreeLibrary(dll);
  CloseHandle(process);
  CloseHandle(controller);
  UnmapViewOfFile(s);
  CloseHandle(map);
  return 0;
}
