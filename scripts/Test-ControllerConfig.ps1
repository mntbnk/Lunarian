$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/controller-config-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-controller-config.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-controller-config.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller configuration test compilation failed'}
    & "$out/test-controller-config.exe"
    if($LASTEXITCODE -ne 0){throw 'Controller configuration tests failed'}
}finally{$env:PATH=$previous}
