$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/ge-finish-dispatch-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-ge-finish-dispatch.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-ge-finish-dispatch.exe"
    if($LASTEXITCODE -ne 0){throw 'GE finish dispatch compilation failed'}
    & "$out/test-ge-finish-dispatch.exe"
    if($LASTEXITCODE -ne 0){throw 'GE finish dispatch tests failed'}
}finally{$env:PATH=$previous}
