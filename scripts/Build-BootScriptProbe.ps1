$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/boot-script-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$bin=Join-Path $root 'tools/w64devkit/bin'
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-boot-script.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-boot-script.exe"
    if($LASTEXITCODE -ne 0){throw 'Boot script inspection compilation failed'}
    & "$out/inspect-boot-script.exe" $elf "$out/boot-script.bin" > "$out/commands.txt"
    if($LASTEXITCODE -ne 0){throw 'Bounded boot script analysis failed'}
    foreach($range in @(@('catalog-loader','0892308C','4A'),@('context-loader','089231B4','99'),@('object-loader','08925FE0','2C'),@('object-update','089262A0','40'),@('full-decoder','088F858C','66'))){
        & "$root/build/framework/dump_function.exe" $elf $range[1] $range[2] > "$out/$($range[0])-disassembly.txt"
        if($LASTEXITCODE -ne 0){throw 'Boot loading disassembly failed'}
    }
    @(
        'name,address,size'
        'boot_size,0x088F8554,0x38'
        'boot_decoder_init,0x088F8774,0x84'
        'boot_decoder_step,0x088F87F8,0x1E0'
        'boot_byte_fill,0x089FFD2C,0x34'
        'boot_argument_caller,0x0880F838,0x28'
        'boot_clock_wrapper,0x088F0FC4,0x44'
        'boot_read_argument,0x089236E0,0x94'
        'boot_dispatcher,0x089228A4,0x1F0'
        'boot_read_word,0x08922C84,0x38'
        'boot_command_loop,0x08922CBC,0x1F8'
        'boot_read_half,0x08923654,0x8C'
        'boot_wait_command,0x08923904,0x30'
    ) | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Boot script recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in Import-Csv -LiteralPath "$out/functions.csv"){
        $outputPath="$out/guarded-$($unit.name).cpp"
        Write-SasGuardedUnit $inputPath $outputPath $unit.name
        $inputPath=$outputPath
    }
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-boot-script.cpp" $inputPath "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-boot-script.exe"
    if($LASTEXITCODE -ne 0){throw 'Boot script probe compilation failed'}
    foreach($budget in @(5,17,64,459)){
        & "$out/probe-boot-script.exe" $elf "$out/boot-script.bin" $budget
        if($LASTEXITCODE -ne 0){throw 'Native boot script probe failed'}
    }
}finally{$env:PATH=$previousPath}
