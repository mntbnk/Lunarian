param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DecodeRegistrationProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/decode-idle-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/decode-registration-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'decode_state_ready,0x088FB8D8,0x1C'
    'decode_state_get,0x088FB8F4,0xC'
    'decode_process,0x088FBAD8,0x108'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Decode idle generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/decode-idle-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Decode idle compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/decode-idle-probe.exe" $elf --decode-idle
    if ($LASTEXITCODE -ne 10) { throw 'Decode idle execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
