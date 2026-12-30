@rem SPDX-License-Identifier: CPAL-1.0
@rem The contents of this file are subject to the Common Public Attribution License Version 1.0
@rem (the "License"); you may not use this file except in compliance with the License. You may
@rem obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
@rem The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
@rem been added to cover use of software over a computer network and provide for limited
@rem attribution for the Original Developer. In addition, Exhibit A has been modified to be
@rem consistent with Exhibit B.
@rem Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
@rem ANY KIND, either express or implied. See the License for the specific language governing
@rem rights and limitations under the License.
@rem The Original Code is ICC Navigator and RouteForge, including their original build scripts and
@rem tests.
@rem The Initial Developer and Original Developer is HighCard9.
@rem All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
@echo off
powershell.exe -NoProfile -File "%~dp0build.ps1" %*
exit /b %errorlevel%
