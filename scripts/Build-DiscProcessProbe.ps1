param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DiscFinishProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/disc-process-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/disc-finish-probe/functions.csv" | Set-Content "$out/functions.csv"
@('disc_exists,0x088FC08C,0x1C','disc_get,0x088FC0A8,0xC','disc_process,0x088FD5AC,0x440') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Disc processing generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/disc-process-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Disc processing compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/disc-process-probe.exe" $elf --disc-process
    if ($LASTEXITCODE -ne 10) { throw 'Disc processing execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
