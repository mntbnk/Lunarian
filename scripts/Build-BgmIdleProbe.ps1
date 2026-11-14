param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-BgmProcessProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/bgm-idle-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/bgm-process-probe/functions.csv" | Set-Content "$out/functions.csv"
'bgm_idle_handler,0x08929E1C,0x64' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 idle generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/bgm-idle-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 idle compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/bgm-idle-probe.exe" $elf --bgm-idle
    if ($LASTEXITCODE -ne 10) { throw 'Bgm0 idle execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
