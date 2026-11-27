$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/ge-edram-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-ge-edram.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-ge-edram.exe"
    if($LASTEXITCODE -ne 0){throw 'EDRAM test compilation failed'}
    & "$out/test-ge-edram.exe"
    if($LASTEXITCODE -ne 0){throw 'EDRAM tests failed'}
}finally{$env:PATH=$previous}
