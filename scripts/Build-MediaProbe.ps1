param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DiscProbe.ps1"
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/media-probe'
New-Item -ItemType Directory -Force $out | Out-Null
# Same 153-routine corpus. The native probe verifies the opened ISO itself.
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$root/local/disc-probe/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/media-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Media probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-umd-medium.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/test-umd-medium.exe"
if ($LASTEXITCODE -ne 0) { throw 'Media test compilation failed' }
& "$out/test-umd-medium.exe" $out
if ($LASTEXITCODE -ne 0) { throw 'Media tests failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-umd-activation.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-umd-activation.exe"
if ($LASTEXITCODE -ne 0) { throw 'Activation test compilation failed' }
& "$out/test-umd-activation.exe"
if ($LASTEXITCODE -ne 0) { throw 'Activation tests failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-umd-drive-wait.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-umd-drive-wait.exe"
if ($LASTEXITCODE -ne 0) { throw 'Drive wait test compilation failed' }
& "$out/test-umd-drive-wait.exe"
if ($LASTEXITCODE -ne 0) { throw 'Drive wait tests failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/media-probe.exe" $elf --umd-medium
    if ($LASTEXITCODE -ne 10) { throw 'Dump-backed medium execution probe failed' }
    & "$out/media-probe.exe" $elf --umd-activate
    if ($LASTEXITCODE -ne 10) { throw 'Dump-backed activation execution probe failed' }
    & "$out/media-probe.exe" $elf --umd-drive-wait
    if ($LASTEXITCODE -ne 10) { throw 'UMD drive wait execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
