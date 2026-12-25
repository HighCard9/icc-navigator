@echo off
setlocal
cd /d "%~dp0"
if not exist "maps\" (
  echo maps\ is missing. Run run-maps.cmd first.
  exit /b 1
)
if not exist "vmaps\" (
  echo vmaps\ is missing. Extract vmaps before building mmaps.
  exit /b 1
)
if not exist "dbc\LiquidType.dbc" (
  echo Extracting DBC files because mmaps_generator needs dbc\LiquidType.dbc.
  "%~dp0mapextractor.exe" -e 2 -i "%CD%" -o "%CD%" >> "%CD%\mmaps-farm.log" 2>&1
)
if not exist "dbc\LiquidType.dbc" (
  echo dbc\LiquidType.dbc is still missing.
  exit /b 1
)
if not exist "mmaps\" mkdir mmaps
echo Building Elwynn farm tiles only. Log: %CD%\mmaps-farm.log
> "%CD%\mmaps-farm.log" echo Elwynn farm mmap build
rem --tile takes tileX,tileY. The map and mmtile names are map + tileY + tileX,
rem so the Elwynn farm block is --tile 31..33,49..51 and writes 0004931..0005133.
for %%X in (31 32 33) do (
  for %%Y in (49 50 51) do (
    echo tile %%X,%%Y
    echo tile %%X,%%Y>> "%CD%\mmaps-farm.log"
    "%~dp0mmaps_generator.exe" 0 --tile %%X,%%Y --maxAngle 50 --maxAngleNotSteep 50 --silent --threads 2 >> "%CD%\mmaps-farm.log" 2>&1
    if errorlevel 1 (
      echo mmaps_generator failed on tile %%X,%%Y. See mmaps-farm.log
      exit /b 1
    )
    if not exist "mmaps\000%%Y%%X.mmtile" (
      echo mmaps_generator wrote no mmaps\000%%Y%%X.mmtile for --tile %%X,%%Y. See mmaps-farm.log
      exit /b 1
    )
    for %%F in ("mmaps\000%%Y%%X.mmtile") do if %%~zF EQU 0 (
      echo mmaps\000%%Y%%X.mmtile is empty for --tile %%X,%%Y. See mmaps-farm.log
      exit /b 1
    )
  )
)
if not exist "mmaps\000.mmap" (
  echo mmaps\000.mmap was not written. See mmaps-farm.log
  exit /b 1
)
echo MMaps written to %CD%\mmaps
echo Copy 000.mmap and the new .mmtile files into Navigator data\mmaps
echo See mmaps-farm.log
