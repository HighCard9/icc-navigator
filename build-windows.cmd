@echo off
setlocal
cd /d "%~dp0"
where zig >nul 2>nul
if errorlevel 1 (
  echo Install Zig 0.13.0 and put zig.exe on PATH to build from source.
  exit /b 1
)
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG -shared src/bridge_dll.cpp -o ICCInput32.dll -luser32
if errorlevel 1 exit /b %errorlevel%
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG src/bridge_helper.cpp -o ICCInputHost32.exe -municode -luser32 -ladvapi32
if errorlevel 1 exit /b %errorlevel%
zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -DNDEBUG -I vendor/Detour/Include src/app.cpp src/navigation.cpp vendor/Detour/Source/DetourAlloc.cpp vendor/Detour/Source/DetourAssert.cpp vendor/Detour/Source/DetourCommon.cpp vendor/Detour/Source/DetourNavMesh.cpp vendor/Detour/Source/DetourNavMeshBuilder.cpp vendor/Detour/Source/DetourNavMeshQuery.cpp vendor/Detour/Source/DetourNode.cpp -o ICCNavigator.exe -municode -Wl,--subsystem,windows -luser32 -lgdi32 -lcomdlg32 -lversion -lgdiplus
exit /b %errorlevel%
