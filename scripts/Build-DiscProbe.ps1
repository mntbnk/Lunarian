$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-MainAttributeProbe.ps1"
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/disc-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/main-attribute-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'disc_worker_entry,0x08932BF4,0x70'
    'disc_umd_initialize,0x08902200,0x7C'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Disc probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/disc-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Disc probe compilation failed' }
& "$out/disc-probe.exe" $elf --disc-start
if ($LASTEXITCODE -ne 10) { throw 'Disc startup execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-umd-callback-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-umd-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD registration test compilation failed' }
& "$out/test-umd-callback-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'UMD registration tests failed' }
& "$out/disc-probe.exe" $elf --umd-registration
if ($LASTEXITCODE -ne 10) { throw 'UMD registration execution probe failed' }
