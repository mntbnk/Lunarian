param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DiscBufferProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/disc-finish-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/disc-buffer-probe/functions.csv" | Set-Content "$out/functions.csv"
'disc_set_error,0x088FBBE8,0xF4' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Disc completion generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/disc-finish-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Disc completion compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/disc-finish-probe.exe" $elf --disc-finish
    if ($LASTEXITCODE -ne 10) { throw 'Disc completion execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
