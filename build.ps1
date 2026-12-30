param([string]$Zig = "zig")
$ErrorActionPreference = "Stop"
$Zig = (Get-Command $Zig -CommandType Application).Source
function Invoke-ZigBuild {
    & $Zig @args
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
    Write-Host "Build complete in bin"
} finally { Pop-Location }
