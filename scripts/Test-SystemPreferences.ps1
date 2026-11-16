$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/system-preferences-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-system-preferences.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-system-preferences.exe"
    if($LASTEXITCODE -ne 0){throw 'System preference test compilation failed'}
    & "$out/test-system-preferences.exe"
    if($LASTEXITCODE -ne 0){throw 'System preference tests failed'}
}finally{$env:PATH=$previous}
