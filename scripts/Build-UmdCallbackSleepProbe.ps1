param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DiscProcessProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/umd-callback-sleep-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/disc-process-probe/functions.csv" | Set-Content "$out/functions.csv"
'umd_notification_body,0x08902140,0x94' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'UMD callback sleep generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/umd-callback-sleep-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD callback sleep compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-callback-sleep.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-callback-sleep.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback sleep test compilation failed' }
& "$out/test-callback-sleep.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback sleep tests failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/umd-callback-sleep-probe.exe" $elf --umd-callback-sleep
    if ($LASTEXITCODE -ne 10) { throw 'UMD callback sleep execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
