$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/display-mode-peer-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-display-mode-peer.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-display-mode-peer.exe"
    if($LASTEXITCODE){throw 'Ready-peer display test compilation failed'}
    & "$out/test-display-mode-peer.exe"
    if($LASTEXITCODE){throw 'Ready-peer display tests failed'}
}finally{$env:PATH=$previous}
