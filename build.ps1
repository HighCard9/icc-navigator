# SPDX-License-Identifier: CPAL-1.0
# The contents of this file are subject to the Common Public Attribution License Version 1.0
# (the "License"); you may not use this file except in compliance with the License. You may
# obtain a copy of the License at https://github.com/HighCard9/icc-navigator/blob/main/LICENSE.
# The License is based on the Mozilla Public License Version 1.1 but Sections 14 and 15 have
# been added to cover use of software over a computer network and provide for limited
# attribution for the Original Developer. In addition, Exhibit A has been modified to be
# consistent with Exhibit B.
# Software distributed under the License is distributed on an "AS IS" basis, WITHOUT WARRANTY OF
# ANY KIND, either express or implied. See the License for the specific language governing
# rights and limitations under the License.
# The Original Code is ICC Navigator and RouteForge, including their original build scripts and
# tests.
# The Initial Developer and Original Developer is HighCard9.
# All portions written by HighCard9 are Copyright (c) 2026 HighCard9. All Rights Reserved.
param([string]$Zig = "zig", [string]$ExtractionTools)
$ErrorActionPreference = "Stop"
$Zig = (Get-Command $Zig -CommandType Application).Source
function Invoke-ZigBuild {
    & $Zig @args -g0 -s
    if ($LASTEXITCODE) { throw "Zig failed with exit code $LASTEXITCODE" }
}
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force bin | Out-Null
    $cpp = @("c++", "-std=c++17", "-Isrc", "-O2")
    Write-Host "Building offline checks"
    Invoke-ZigBuild @cpp -fno-access-control tests/check.cpp -o bin/check.exe -luser32 -lversion
    Invoke-ZigBuild @cpp -fno-access-control tests/flight9.cpp src/vmap_collision.cpp -o bin/flight.exe
    Push-Location bin
    try {
        & .\check.exe
        if ($LASTEXITCODE) { throw "Input and combat checks failed" }
        & .\flight.exe
        if ($LASTEXITCODE) { throw "Flight checks failed" }
    } finally { Pop-Location }
    Write-Host "Building Navigator and RouteForge"
    $detour = (Get-ChildItem src/Detour*.cpp).FullName
    Invoke-ZigBuild @cpp -DNDEBUG src/app.cpp src/navigation.cpp src/vmap_collision.cpp src/world_map_image.cpp @detour -o bin/ICCNavigator.exe -municode '-Wl,--subsystem,windows' -luser32 -lgdi32 -lcomdlg32 -lversion -lgdiplus
    Invoke-ZigBuild @cpp RouteForge/source/forge.cpp src/vmap_collision.cpp -o bin/RouteForge.exe
    Write-Host "Building 32-bit client components"
    Invoke-ZigBuild @cpp -target x86-windows-gnu -DNDEBUG -shared src/bridge_dll.cpp -o bin/ICCInput32.dll -luser32 -ld3d9
    Invoke-ZigBuild @cpp -target x86-windows-gnu -DNDEBUG src/bridge_helper.cpp -o bin/ICCInputHost32.exe -municode -luser32 -ladvapi32
    Write-Host "Building map extractor"
    $flags = @("-Ivendor/miniz","-Ivendor/bzip2","-Ivendor/blast","-DMINIZ_NO_ARCHIVE_APIS","-DMINIZ_NO_STDIO","-DMINIZ_NO_TIME","-DNDEBUG")
    $objects = foreach ($file in Get-ChildItem vendor/miniz/*.c,vendor/blast/*.c,vendor/bzip2/*.c) {
        $obj = "bin/$($file.BaseName).o"
        Invoke-ZigBuild cc -O2 @flags -c $file.FullName -o $obj | Out-Host
        $obj
    }
    Invoke-ZigBuild @cpp @flags tools/extract_wow_maps.cpp src/world_map_image.cpp src/world_map_extract.cpp src/mpq_reader.cpp @objects -o bin/ExtractWowMaps.exe
    Copy-Item LICENSE.txt,SOURCES.md -Destination bin
    Copy-Item vendor/License.txt -Destination bin/Detour-LICENSE.txt
    Copy-Item vendor/bzip2/LICENSE -Destination bin/bzip2-LICENSE.txt
    if ($ExtractionTools) {
        & .\tools\BuildSetup.ps1 -ExtractionTools $ExtractionTools -Destination bin
    }
    Write-Host "Build complete in bin"
} finally { Pop-Location }
