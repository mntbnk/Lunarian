$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
# Always rebuild/recheck the preceding corpus before deriving this experiment.
& "$PSScriptRoot/Build-BootProbe.ps1"
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/callback-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/boot-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'memory_stick_callback,0x088FE4C4,0x84'
    'power_callback,0x088F0CE4,0x28'
    'power_flags_process,0x088F7178,0x6C'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Callback probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/callback-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-callback-dispatch.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-callback-dispatch.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback dispatch test compilation failed' }
& "$out/test-callback-dispatch.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback dispatch tests failed' }
& "$out/callback-probe.exe" $elf --callback-bodies
if ($LASTEXITCODE -ne 10) { throw 'Callback body execution probe failed' }
