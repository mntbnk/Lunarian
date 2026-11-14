param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DiscCtorProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/disc-buffer-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/disc-ctor-probe/functions.csv" | Set-Content "$out/functions.csv"
'disc_aligned_buffer,0x08930D4C,0xB4' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Disc buffer generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/disc-buffer-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Disc buffer compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/disc-buffer-probe.exe" $elf --disc-buffer
    if ($LASTEXITCODE -ne 10) { throw 'Disc buffer execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
