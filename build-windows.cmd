@echo off
setlocal
cd /d "%~dp0"
where zig >nul 2>nul
if errorlevel 1 (
  echo Install Zig 0.13.0 and put zig.exe on PATH to build from source.
  exit /b 1
)
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG -shared src/bridge_dll.cpp -o ICCInput32.dll -luser32 -ld3d9
if errorlevel 1 exit /b %errorlevel%
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG src/bridge_helper.cpp -o ICCInputHost32.exe -municode -luser32 -ladvapi32
if errorlevel 1 exit /b %errorlevel%
for /f %%s in ('git rev-parse --short HEAD') do set ICC_SHA=%%s
if "%ICC_SHA%"=="" set ICC_SHA=unknown
zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -DNDEBUG -DICC_NAVIGATOR_GIT_SHA=\"%ICC_SHA%\" -I vendor/Detour/Include src/app.cpp src/navigation.cpp src/vmap_collision.cpp src/world_map_image.cpp vendor/Detour/Source/DetourAlloc.cpp vendor/Detour/Source/DetourAssert.cpp vendor/Detour/Source/DetourCommon.cpp vendor/Detour/Source/DetourNavMesh.cpp vendor/Detour/Source/DetourNavMeshBuilder.cpp vendor/Detour/Source/DetourNavMeshQuery.cpp vendor/Detour/Source/DetourNode.cpp -o ICCNavigator.exe -municode -Wl,--subsystem,windows -luser32 -lgdi32 -lcomdlg32 -lversion -lgdiplus
if errorlevel 1 exit /b %errorlevel%
for %%f in (vendor\miniz\miniz.c vendor\miniz\miniz_tinfl.c vendor\miniz\miniz_tdef.c vendor\blast\blast.c vendor\bzip2\bzlib.c vendor\bzip2\compress.c vendor\bzip2\decompress.c vendor\bzip2\blocksort.c vendor\bzip2\huffman.c vendor\bzip2\crctable.c vendor\bzip2\randtable.c) do (
  zig cc -target x86_64-windows-gnu -O2 -DNDEBUG -I vendor/miniz -I vendor/bzip2 -I vendor/blast -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -c %%f -o %%~nf.o
  if errorlevel 1 exit /b %errorlevel%
)
zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -DNDEBUG -I vendor/miniz -I vendor/bzip2 -I vendor/blast -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_STDIO -DMINIZ_NO_TIME tools/extract_wow_maps.cpp src/world_map_image.cpp src/world_map_extract.cpp src/mpq_reader.cpp miniz.o miniz_tinfl.o miniz_tdef.o blast.o bzlib.o compress.o decompress.o blocksort.o huffman.o crctable.o randtable.o -o ExtractWowMaps.exe
if errorlevel 1 exit /b %errorlevel%
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG -shared src/mob_back_dll.cpp -o MobBackVisuals32.dll -luser32 -ld3d9
if errorlevel 1 exit /b %errorlevel%
zig c++ -target x86-windows-gnu -std=c++17 -O2 -DNDEBUG src/mob_back_overlay.cpp -o MobBackOverlay.exe -municode -Wl,--subsystem,windows -luser32 -lgdi32 -lcomctl32 -lversion
if errorlevel 1 exit /b %errorlevel%
del miniz.o miniz_tinfl.o miniz_tdef.o blast.o bzlib.o compress.o decompress.o blocksort.o huffman.o crctable.o randtable.o >nul 2>nul
exit /b %errorlevel%
