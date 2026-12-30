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
#undef NDEBUG
#define UNICODE
#define _UNICODE
#include "windows_bridge_input.h"
#define main checkDefense
#include "testcase.cpp"
#undef main
int main(){
  checkDefense();
  BridgeShared ipc{};
  BackgroundInput input;
  input.shared_=&ipc;
  assert(!input.pulseKey('2'));
  ipc.run=1;ipc.hookReady=1;ipc.target=55;ipc.status=2;
  assert(input.attachedTo(55)&&!input.attachedTo(56));
  assert(input.pulseKey('2') && ipc.interactVk==50 && input.keyPending());
  assert(!input.pulseKey('3') && ipc.interactVk==50);
  ipc.interactApplied=ipc.interactPulse;
  assert(!input.keyPending());
  assert(input.pulseKey('3') && ipc.interactVk==51 && ipc.interactPulse==2);
  input.shared_=nullptr;
  std::cout<<"PASS bridge key codes, pending guard and acknowledgement\n";
}


