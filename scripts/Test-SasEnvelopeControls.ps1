$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/sas-envelope-controls-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try {
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-sas-envelope-controls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-envelope-controls.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS envelope control test compilation failed'}
    & "$out/test-sas-envelope-controls.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS envelope control behavior tests failed'}
}finally{$env:PATH=$previousPath}
