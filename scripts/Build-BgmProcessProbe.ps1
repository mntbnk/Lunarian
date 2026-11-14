param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-BgmStartProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/bgm-process-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/bgm-start-probe/functions.csv" | Set-Content "$out/functions.csv"
'bgm_process,0x0892A78C,0x34C' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 processing generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/bgm-process-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Bgm0 processing compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/bgm-process-probe.exe" $elf --bgm-process
    if ($LASTEXITCODE -ne 10) { throw 'Bgm0 processing execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
