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

// F8 emergency stop for one or many Navigator instances. RegisterHotKey can
// fail when another process already owns VK_F8; movement must stay available
// and the 50 ms timer still polls GetAsyncKeyState as a fallback.
inline bool movementStopHotkeyReady(bool /*registered*/) { return true; }

inline bool emergencyStopRequested(bool asyncF8Down, bool hotkeyMessage) {
  return asyncF8Down || hotkeyMessage;
}
