$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
if ((Get-FileHash $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D') { throw 'Unreviewed executable' }
$out = Join-Path $root 'local/boot-probe'
New-Item -ItemType Directory -Force $out | Out-Null
# Reviewed entry routine, user thread through its tail blocks, and first heap
# helper. This remains a narrow diagnostic translation, not a full corpus.
'name,address,size', 'module_start,0x089FE9B0,0x120', 'user_main,0x089FEAD0,0x2E8', 'startup_heap,0x089FEED0,0xF0', 'byte_fill,0x089FFD2C,0x34' | Set-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/boot-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Probe compilation failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-version-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-version-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Version test compilation failed' }
& "$out/test-version-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Version tests failed' }
& "$out/boot-probe.exe" $elf --baseline
if ($LASTEXITCODE -ne 10) { throw 'Baseline execution changed' }
& "$out/boot-probe.exe" $elf
$result = $LASTEXITCODE
if ($result -ne 10) { throw "Unexpected diagnostic exit: $result" }
Write-Output 'Diagnostic stopped. Exit 10 means incomplete execution, never title-screen success.'
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread test compilation failed' }
& "$out/test-thread-services.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread tests failed' }
& "$out/boot-probe.exe" $elf --threads
if ($LASTEXITCODE -ne 10) { throw 'Dormant-thread probe changed unexpectedly' }
& "$out/boot-probe.exe" $elf --run-thread
if ($LASTEXITCODE -ne 10) { throw 'Thread execution probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-thread-start.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-thread-start.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread start test compilation failed' }
& "$out/test-thread-start.exe"
if ($LASTEXITCODE -ne 0) { throw 'Thread start tests failed' }
& "$out/boot-probe.exe" $elf --heap
if ($LASTEXITCODE -ne 10) { throw 'Heap probe failed' }
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-user-memory.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-user-memory.exe"
if ($LASTEXITCODE -ne 0) { throw 'Allocator test compilation failed' }
& "$out/test-user-memory.exe"
if ($LASTEXITCODE -ne 0) { throw 'Allocator tests failed' }
