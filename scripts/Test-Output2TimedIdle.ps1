$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/output2-timed-idle-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    'name,address,size' | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Timed output import generation failed'}
    & "$bin/g++.exe" -std=c++20 -O2 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-output2-timed-idle.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-output2-timed-idle.exe"
    if($LASTEXITCODE -ne 0){throw 'Timed output compilation failed'}
    & "$out/test-output2-timed-idle.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'Timed output behavior failed'}
}finally{$env:PATH=$previousPath}
