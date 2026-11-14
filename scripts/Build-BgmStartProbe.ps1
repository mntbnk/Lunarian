param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DataIdleProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/bgm-start-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/data-idle-probe/functions.csv" | Set-Content "$out/functions.csv"
@('bgm_entry,0x08932EB8,0x50','bgm_lookup,0x08929088,0x18') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 startup generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/bgm-start-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 startup compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/bgm-start-probe.exe" $elf --bgm-start
    if ($LASTEXITCODE -ne 10) { throw 'Bgm0 startup execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
