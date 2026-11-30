$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/gu-context-setup-test'
New-Item -ItemType Directory -Force -Path $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-gu-context-setup.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-gu-context-setup.exe"
    if($LASTEXITCODE -ne 0){throw 'GU context setup test compilation failed'}
    & "$out/test-gu-context-setup.exe"
    if($LASTEXITCODE -ne 0){throw 'GU context setup test failed'}
}finally{$env:PATH=$previousPath}
