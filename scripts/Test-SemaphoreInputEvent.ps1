$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/semaphore-input-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-semaphore-input-event.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-semaphore-input-event.exe"
    if($LASTEXITCODE -ne 0){throw 'Semaphore input-event test compilation failed'}
    & "$out/test-semaphore-input-event.exe"
    if($LASTEXITCODE -ne 0){throw 'Semaphore input-event tests failed'}
}finally{$env:PATH=$previous}
