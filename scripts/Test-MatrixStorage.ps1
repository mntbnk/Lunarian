$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$out=Join-Path $root 'local/matrix-storage-tests'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    @('name,address,size','graphics_matrix_store,0x08A17FF8,0x104','graphics_matrix_callback_set,0x08918938,0xC','graphics_orthographic,0x0891C08C,0x6C','gu_command_cursor_query,0x08A0F414,0x3C') | Set-Content "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE){throw 'Matrix tests generation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-matrix-storage.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/test-matrix-storage.exe"
    if($LASTEXITCODE){throw 'Matrix tests compilation failed'}
    & "$out/test-matrix-storage.exe" $elf
    if($LASTEXITCODE){throw 'Matrix storage tests failed'}
}finally{$env:PATH=$previous}
