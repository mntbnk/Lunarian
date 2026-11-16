$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/storage-capacity-probe'
$storage=Join-Path $root 'local/memstick'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out,$storage | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    foreach($name in @('test-storage-capacity','test-memstick-services')){
        & "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/$name.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/$name.exe"
        if($LASTEXITCODE -ne 0){throw "$name build failed"}
        if($name -eq 'test-storage-capacity'){& "$out/$name.exe" $storage}else{& "$out/$name.exe"}
        if($LASTEXITCODE -ne 0){throw "$name failed"}
    }
}finally{$env:PATH=$previous}
