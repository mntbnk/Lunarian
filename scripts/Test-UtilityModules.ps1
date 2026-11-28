$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$previousPath=$env:PATH
try {
    $env:PATH="$bin;$env:PATH"
    $out=Join-Path $root 'local/module-contract-probe'
    New-Item -ItemType Directory -Force $out | Out-Null
    foreach($name in @('test-utility-modules','test-utility-module-timing','test-sas-module-load','test-atrac-module-load')){
        & "$bin/g++.exe" -std=c++20 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/$name.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/$name.exe"
        if($LASTEXITCODE -ne 0){throw "$name compilation failed"}
        & "$out/$name.exe"
        if($LASTEXITCODE -ne 0){throw "$name failed"}
    }
}finally{$env:PATH=$previousPath}
