param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-IdleDelayProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
foreach ($test in @('iso-volume','umd-event')) {
    & "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-$test.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$root/build/test-$test.exe"
    if ($LASTEXITCODE -ne 0) { throw "$test compilation failed" }
    & "$root/build/test-$test.exe"
    if ($LASTEXITCODE -ne 0) { throw "$test failed" }
}
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/umd-event-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/idle-delay-probe/functions.csv" | Set-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'UMD event generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/umd-event-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD event compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/umd-event-probe.exe" $elf --umd-event
    if ($LASTEXITCODE -ne 10) { throw 'UMD event execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
