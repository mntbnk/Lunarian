$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$base=Join-Path $root 'local/dev-resume-probe/functions.csv'
if(!(Test-Path -LiteralPath $base)){throw 'Generate the canonical boot corpus with Build-DevResumeProbe.ps1 first'}
$out=Join-Path $root 'local/player-construction-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-sas-calls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-calls.exe"
    if($LASTEXITCODE -ne 0){throw 'Audio output call scanner compilation failed'}
    foreach($item in @(@('reserve','08A2F530','0x0892C50C'),@('blocking-output','08A2F538','0x0892BAC8'))){
        & "$out/inspect-calls.exe" $elf $item[1] > "$out/$($item[0])-callers.csv"
        if($LASTEXITCODE -ne 0){throw 'Audio output call scan failed'}
        $calls=@(Import-Csv -LiteralPath "$out/$($item[0])-callers.csv")
        if($calls.Count -ne 1 -or $calls[0].call_site -ne $item[2] -or $calls[0].relocated_mips26 -ne 'true'){throw 'Audio output call map differs from review'}
    }
    Get-Content -LiteralPath $base | Set-Content -LiteralPath "$out/functions.csv"
    @('player_reset,0x0892AAD8,0x48','player_construct,0x0892AB20,0x19C','player_factory,0x0892ACBC,0x17C','player_source_valid,0x08929050,0x38','player_worker_entry,0x08932E68,0x50','player_lookup,0x0892B014,0x18','player_outer_process,0x0892BB30,0x310','player_source_stopped,0x08929CA4,0x38','player_post_process,0x0892B818,0x318','player_source_controls,0x08929D2C,0x88','player_volume_process,0x0892B414,0xD4','player_sdk_volume,0x08A1F3B8,0x70') | Add-Content -LiteralPath "$out/functions.csv"
    $units=@(Import-Csv -LiteralPath "$out/functions.csv")
    if($units.Count -ne 202 -or @($units | ForEach-Object { [Convert]::ToUInt32($_.address,16) } | Select-Object -Unique).Count -ne 202){throw 'Unexpected base corpus/duplicate functions'}
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Player construction generation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in $units | Select-Object -Last 12){
        $outputPath="$out/guarded-$($unit.name).cpp"
        Write-SasGuardedUnit $inputPath $outputPath $unit.name
        $inputPath=$outputPath
    }
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_PLAYER_CONSTRUCT_PROBE "-I$root/external/framework-1/include" "-I$PSScriptRoot" -c "$PSScriptRoot/boot-probe.cpp" -o "$out/harness.o"
    if($LASTEXITCODE -ne 0){throw 'Player construction harness compilation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" -c $inputPath -o "$out/generated.o"
    if($LASTEXITCODE -ne 0){throw 'Player construction AOT compilation failed'}
    & "$bin/g++.exe" "$out/harness.o" "$out/generated.o" "$root/build/framework/libpsprecomp_core.a" -o "$out/player-construction-probe.exe"
    if($LASTEXITCODE -ne 0){throw 'Player construction linking failed'}
    & "$out/player-construction-probe.exe" $elf --thread-args
    if($LASTEXITCODE -ne 0){throw 'Native player construction checks failed'}
}finally{$env:PATH=$previousPath}
