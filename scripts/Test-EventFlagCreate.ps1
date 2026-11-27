$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/event-flag-create-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-event-flag-create.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-event-flag-create.exe"
    if($LASTEXITCODE -ne 0){throw 'Event flag test compilation failed'}
    & "$out/test-event-flag-create.exe"
    if($LASTEXITCODE -ne 0){throw 'Event flag tests failed'}
}finally{$env:PATH=$previous}
