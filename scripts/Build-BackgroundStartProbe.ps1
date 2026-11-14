param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-Bgm1Probe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/background-start-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/bgm1-probe/functions.csv" | Set-Content "$out/functions.csv"
@('background_entry,0x08932B1C,0x38','background_initialize,0x08931B10,0x94','background_construct,0x08931A14,0xFC','background_get,0x08931C84,0xC') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Background startup generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/background-start-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Background startup compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/background-start-probe.exe" $elf --background-start
    if ($LASTEXITCODE -ne 10) { throw 'Background startup execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
