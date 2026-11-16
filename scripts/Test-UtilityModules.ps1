$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$previousPath=$env:PATH
try {
    $env:PATH="$bin;$env:PATH"
    $out=Join-Path $root 'local/module-contract-probe'
    New-Item -ItemType Directory -Force $out | Out-Null
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-utility-modules.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-utility-modules.exe"
    if($LASTEXITCODE -ne 0){throw 'Module contract test compilation failed'}
    & "$out/test-utility-modules.exe"
    if($LASTEXITCODE -ne 0){throw 'Module contract tests failed'}
}finally{$env:PATH=$previousPath}
