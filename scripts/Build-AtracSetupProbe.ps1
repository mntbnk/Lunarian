$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$out=Join-Path $root 'local/atrac-setup-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    @('name,address,size','atrac_source_setup,0x0892A328,0x1E4','setup_mutex_construct,0x08931E08,0x8C','setup_kernel_construct,0x0893202C,0x40','setup_sync_lock,0x08931F54,0x68','setup_sync_unlock,0x08931FBC,0x68','setup_kernel_lock,0x089320AC,0x48','setup_kernel_unlock,0x089320F4,0x48') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Native setup generation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in Import-Csv -LiteralPath "$out/functions.csv"){
        $outputPath="$out/guarded-$($unit.name).cpp"
        Write-SasGuardedUnit $inputPath $outputPath $unit.name
        $inputPath=$outputPath
    }
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "-I$ffmpeg/include" "$PSScriptRoot/probe-atrac-setup.cpp" $inputPath "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/probe-atrac-setup.exe"
    if($LASTEXITCODE -ne 0){throw 'Native setup compilation failed'}
    & "$out/probe-atrac-setup.exe" $elf "$root/local/archive-audio-probe/PAC1.BIN-align-560.at3" --guards
    if($LASTEXITCODE -ne 0){throw 'SetData wait guards failed'}
    foreach($sample in @('local/codec-fixtures/PSP_GAME/SND0.AT3','local/archive-audio-probe/PAC1.BIN-align-376.at3','local/archive-audio-probe/PAC1.BIN-align-560.at3','local/archive-audio-probe/PAC1.BIN-align-744.at3')){
        & "$out/probe-atrac-setup.exe" $elf (Join-Path $root $sample)
        if($LASTEXITCODE -ne 0){throw 'Native source setup behavior failed'}
    }
}finally{$env:PATH=$previousPath}
