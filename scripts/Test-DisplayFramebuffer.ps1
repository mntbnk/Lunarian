$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/display-framebuffer-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-display-framebuffer.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-display-framebuffer.exe"
    if($LASTEXITCODE -ne 0){throw 'Framebuffer test compilation failed'}
    & "$out/test-display-framebuffer.exe"
    if($LASTEXITCODE -ne 0){throw 'Framebuffer tests failed'}
}finally{$env:PATH=$previous}
