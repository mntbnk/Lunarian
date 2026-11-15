$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/sas-render-job-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/test-sas-render-job.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-render-job.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS render-job compilation failed'}
    & "$out/test-sas-render-job.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS render-job behavior failed'}
}finally{$env:PATH=$previousPath}
