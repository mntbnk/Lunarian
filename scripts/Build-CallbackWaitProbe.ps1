$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-CallbackProbe.ps1"
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/callback-wait-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/callback-probe/functions.csv" | Set-Content "$out/functions.csv"
# Reviewed complete Main body through its final return, before Background entry.
'main_worker_entry,0x08932904,0x218' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Callback wait probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/callback-wait-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback wait probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-callback-vblank.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-callback-vblank.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback vblank test compilation failed' }
& "$out/test-callback-vblank.exe"
if ($LASTEXITCODE -ne 0) { throw 'Callback vblank tests failed' }
& "$out/callback-wait-probe.exe" $elf --callback-wait
if ($LASTEXITCODE -ne 10) { throw 'Callback wait execution probe failed' }
