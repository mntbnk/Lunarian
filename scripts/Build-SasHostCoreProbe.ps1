$ErrorActionPreference='Stop'
& "$PSScriptRoot/Build-SasWrapperProbe.ps1"
$root=Split-Path $PSScriptRoot -Parent
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/sas-wrapper-probe'
$previousPath=$env:PATH
$previousHistogram=$env:PSPRECOMP_HLE_HISTOGRAM
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-host-core.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-host-core.exe"
    if($LASTEXITCODE -ne 0){throw 'Guarded host-core compilation failed'}
    $env:PSPRECOMP_HLE_HISTOGRAM='1'
    & "$out/probe-sas-host-core.exe" "$root/local/decrypted/main.elf"
    if($LASTEXITCODE -ne 0){throw 'Guarded host-core behavior failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-playback.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-playback.exe"
    if($LASTEXITCODE -ne 0){throw 'Guarded playback compilation failed'}
    & "$out/probe-sas-playback.exe" "$root/local/decrypted/main.elf"
    if($LASTEXITCODE -ne 0){throw 'Guarded playback behavior failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-render-resume.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-render-resume.exe"
    if($LASTEXITCODE -ne 0){throw 'Guarded render-resume compilation failed'}
    & "$out/probe-sas-render-resume.exe" "$root/local/decrypted/main.elf"
    if($LASTEXITCODE -ne 0){throw 'Guarded render-resume behavior failed'}
}finally{$env:PATH=$previousPath;$env:PSPRECOMP_HLE_HISTOGRAM=$previousHistogram}
