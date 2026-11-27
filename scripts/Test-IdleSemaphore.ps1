$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/idle-semaphore-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-idle-semaphore.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-idle-semaphore.exe"
    if($LASTEXITCODE -ne 0){throw 'Idle semaphore test compilation failed'}
    & "$out/test-idle-semaphore.exe"
    if($LASTEXITCODE -ne 0){throw 'Idle semaphore tests failed'}
}finally{$env:PATH=$previous}
