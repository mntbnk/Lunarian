$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-CallbackWaitProbe.ps1"
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/main-attribute-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/callback-wait-probe/functions.csv" | Set-Content "$out/functions.csv"
'main_data_ready,0x088FACD4,0x1C' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Main attribute probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/main-attribute-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Main attribute probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-attributes.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-attributes.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread attribute test compilation failed' }
& "$out/test-thread-attributes.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread attribute tests failed' }
& "$out/main-attribute-probe.exe" $elf --main-attributes
if ($LASTEXITCODE -ne 10) { throw 'Main attribute execution probe failed' }
