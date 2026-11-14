param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-IdleResumeProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/sound-state2-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/idle-resume-probe/functions.csv" | Set-Content "$out/functions.csv"
@('sound_state2,0x0892C46C,0x80','device_request_complete,0x0891D690,0x7C') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Sound state-two generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/sound-state2-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Sound state-two compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/sound-state2-probe.exe" $elf --sound-state2
    if ($LASTEXITCODE -ne 10) { throw 'Sound state-two execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
