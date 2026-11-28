$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$out=Join-Path $root 'local/angle-library-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    @('name,address,size','math_atan2_wrapper,0x08A08BBC,0x164','math_atan2_core,0x08A0966C,0x394','math_isnan_float,0x08A0C320,0x20') | Set-Content "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE){throw 'Angle library generation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-angle-library.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/test-angle-library.exe"
    if($LASTEXITCODE){throw 'Angle library compilation failed'}
    & "$out/test-angle-library.exe" $elf
    if($LASTEXITCODE){throw 'Angle library tests failed'}
}finally{$env:PATH=$previous}
