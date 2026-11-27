$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/ge-stalled-list-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-ge-stalled-list.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-ge-stalled-list.exe"
    if($LASTEXITCODE -ne 0){throw 'Stalled GE test compilation failed'}
    & "$out/test-ge-stalled-list.exe"
    if($LASTEXITCODE -ne 0){throw 'Stalled GE tests failed'}
}finally{$env:PATH=$previous}
