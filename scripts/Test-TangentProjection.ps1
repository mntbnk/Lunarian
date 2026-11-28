$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$out=Join-Path $root 'local/tangent-projection-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    @('name,address,size','math_tan_wrapper,0x08A08B28,0x94','math_tan_core,0x08A0BA24,0x260','projection_butterflies,0x0891BB88,0x8') | Set-Content "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE){throw 'Tangent/butterfly generation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-tangent-projection.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/test-tangent-projection.exe"
    if($LASTEXITCODE){throw 'Tangent/butterfly compilation failed'}
    & "$out/test-tangent-projection.exe" $elf
    if($LASTEXITCODE){throw 'Tangent/butterfly tests failed'}
}finally{$env:PATH=$previous}
