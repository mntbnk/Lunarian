param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DataPoolsProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/data-idle-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/data-pools-probe/functions.csv" | Set-Content "$out/functions.csv"
'data_process,0x088FB1F0,0x158' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Data idle generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/data-idle-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Data idle compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/data-idle-probe.exe" $elf --data-idle
    if ($LASTEXITCODE -ne 10) { throw 'Data idle execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
