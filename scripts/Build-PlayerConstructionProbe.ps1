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
    Get-Content -LiteralPath $base | Set-Content -LiteralPath "$out/functions.csv"
    @('player_reset,0x0892AAD8,0x48','player_construct,0x0892AB20,0x19C','player_factory,0x0892ACBC,0x17C','player_source_valid,0x08929050,0x38','player_worker_entry,0x08932E68,0x50','player_lookup,0x0892B014,0x18') | Add-Content -LiteralPath "$out/functions.csv"
    $units=@(Import-Csv -LiteralPath "$out/functions.csv")
    if($units.Count -ne 196 -or @($units | ForEach-Object { [Convert]::ToUInt32($_.address,16) } | Select-Object -Unique).Count -ne 196){throw 'Unexpected base corpus/duplicate functions'}
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Player construction generation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in $units | Select-Object -Last 6){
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
