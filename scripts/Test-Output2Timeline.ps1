$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/output2-timeline-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O2 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-output2-timeline.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-output2-timeline.exe"
    if($LASTEXITCODE -ne 0){throw 'Output2 timeline compilation failed'}
    & "$out/test-output2-timeline.exe"
    if($LASTEXITCODE -ne 0){throw 'Output2 timeline behavior failed'}
}finally{$env:PATH=$previousPath}
