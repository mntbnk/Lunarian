$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$generated=Join-Path $root 'local/dev-resume-probe/generated.cpp'
if(!(Test-Path -LiteralPath $generated)){throw 'Build-DevResumeProbe.ps1 must first generate the boot corpus from your own ISO'}
$out=Join-Path $root 'local/atrac-manager-context'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $bin=Join-Path $root 'tools/w64devkit/bin'
    $ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$PSScriptRoot/Build-AtracCallerProbe.ps1"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_EXPORT_SOUND_CONTEXT "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" $generated "$root/build/framework/libpsprecomp_core.a" -o "$out/export-context.exe"
    if($LASTEXITCODE -ne 0){throw 'Native sound context exporter compilation failed'}
    & "$out/export-context.exe" $elf --thread-args
    if($LASTEXITCODE -ne 0){throw 'Real initialized sound manager checkpoint/export failed'}
    foreach($sample in @('local/codec-fixtures/PSP_GAME/SND0.AT3','local/archive-audio-probe/PAC1.BIN-align-376.at3','local/archive-audio-probe/PAC1.BIN-align-560.at3','local/archive-audio-probe/PAC1.BIN-align-744.at3')){
        & "$root/local/atrac-caller-probe/probe-atrac-default-grain.exe" $elf (Join-Path $root $sample) "$out/ram.bin"
        if($LASTEXITCODE -ne 0){throw 'Native refill with actual initialized manager failed'}
    }
}finally{$env:PATH=$previousPath}
