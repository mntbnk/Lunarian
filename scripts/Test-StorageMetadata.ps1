$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/storage-metadata-probe'
$fixture=Join-Path $out 'fixtures'
$outside=Join-Path $out 'outside'
New-Item -ItemType Directory -Force $fixture,"$fixture/folder",$outside | Out-Null
if(!(Test-Path -LiteralPath "$fixture/escape")){New-Item -ItemType Junction -Path "$fixture/escape" -Target $outside | Out-Null}
$bin=Join-Path $root 'tools/w64devkit/bin'
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-storage-metadata.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-storage-metadata.exe"
    if($LASTEXITCODE -ne 0){throw 'Metadata test build failed'}
    & "$out/test-storage-metadata.exe" $fixture
    if($LASTEXITCODE -ne 0){throw 'Metadata tests failed'}
}finally{$env:PATH=$previous}
