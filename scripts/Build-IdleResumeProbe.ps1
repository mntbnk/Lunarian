param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-BackgroundIdleProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-idle-sleep.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$root/build/test-idle-sleep.exe"
if ($LASTEXITCODE -ne 0) { throw 'Idle scheduler test compilation failed' }
& "$root/build/test-idle-sleep.exe"
if ($LASTEXITCODE -ne 0) { throw 'Idle scheduler tests failed' }
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/idle-resume-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/background-idle-probe/functions.csv" | Set-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Idle resume generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/idle-resume-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Idle resume compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/idle-resume-probe.exe" $elf --idle-resume
    if ($LASTEXITCODE -ne 10) { throw 'Idle resume execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
