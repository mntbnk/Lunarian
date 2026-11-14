param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-UmdEventProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-umd-replacement.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$root/build/test-umd-replacement.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD replacement test compilation failed' }
& "$root/build/test-umd-replacement.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD replacement tests failed' }
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/umd-prohibit-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/umd-event-probe/functions.csv" | Set-Content "$out/functions.csv"
@('disc_umd_ready,0x089021D4,0x2C','disc_object_initialize,0x088FBEE0,0x98') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'UMD prohibit generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/umd-prohibit-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD prohibit compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/umd-prohibit-probe.exe" $elf --umd-prohibit
    if ($LASTEXITCODE -ne 10) { throw 'UMD prohibit execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
