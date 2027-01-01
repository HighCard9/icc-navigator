# SPDX-License-Identifier: CPAL-1.0
# ICC Navigator and RouteForge created by HighCard9. See LICENSE.
param([Parameter(Mandatory)][string]$ExtractionTools,[Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
$tools=(Resolve-Path -LiteralPath $ExtractionTools).Path
$dest=(New-Item -ItemType Directory -Force -Path $Destination).FullName
$target=(New-Item -ItemType Directory -Force -Path "$dest\Tools").FullName
New-Item -ItemType Directory -Force -Path "$target\licenses" | Out-Null
$source=Join-Path $PSScriptRoot 'SetupEngine.cs'
$entries=[regex]::Matches((Get-Content -Raw -LiteralPath $source),'\{"([a-z0-9_]+\.exe)","([A-F0-9]{64})"\}')
if($entries.Count -ne 4){throw 'Missing extraction tool hashes.'}
foreach($entry in $entries){
    $name=$entry.Groups[1].Value
    $path=Join-Path $tools $name
    if((Get-FileHash -LiteralPath $path).Hash -ne $entry.Groups[2].Value){throw "Unexpected build of $name"}
    Copy-Item -LiteralPath $path -Destination $target -Force
}
foreach($name in 'TrinityCore-COPYING.txt','libmpq-COPYING.txt','g3dlite-LICENSE.txt','bzip2-LICENSE.txt','zlib-LICENSE.txt','recast-LICENSE.txt','fmt-LICENSE.txt'){
    Copy-Item -LiteralPath "$tools\licenses\$name" -Destination "$target\licenses" -Force
}
$csc=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
& $csc /nologo /target:winexe /debug- /optimize+ "/out:$dest\NavigatorSetup.exe" $source "$PSScriptRoot\NavigatorSetup.cs"
if($LASTEXITCODE){throw 'Setup compiler failed.'}
