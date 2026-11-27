$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/idle-vblank-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-idle-vblank.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-idle-vblank.exe"
    if($LASTEXITCODE -ne 0){throw 'Idle vblank compilation failed'}
    & "$out/test-idle-vblank.exe"
    if($LASTEXITCODE -ne 0){throw 'Idle vblank tests failed'}
}finally{$env:PATH=$previous}
