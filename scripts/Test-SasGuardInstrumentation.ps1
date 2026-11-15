$ErrorActionPreference='Stop'
. "$PSScriptRoot/SasAotGuard.ps1"
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/sas-wrapper-probe/instrumentation-tests'
New-Item -ItemType Directory -Force $out | Out-Null
$inputFile=Join-Path $out 'synthetic.cpp'
$outputFile=Join-Path $out 'guarded.cpp'
function Unit([string]$Body){
    return "void fixture_entry(Runtime &rt, Context &ctx, unsigned id, GuestMemory::AotFastView &aot_mem) {`n$Body`n}`nvoid fixture(Runtime &rt, Context &ctx) {}`n"
}
$good=Unit 'auto x=rt.memory().aot_load32(0); rt.memory().aot_store16(4,x); rt.invoke_chained_call(ctx, &aot_mem);'
[IO.File]::WriteAllText($inputFile,$good)
Write-SasGuardedUnit $inputFile $outputFile 'fixture'
$guarded=[IO.File]::ReadAllText($outputFile)
if([IO.File]::ReadAllText($inputFile) -ne $good -or $guarded -notmatch 'SasAotMemoryGuard aot_mem\(raw_aot_view\)' -or
    $guarded -notmatch 'aot_mem.aot_load32' -or $guarded -notmatch 'aot_mem.aot_store16' -or
    $guarded -notmatch '&raw_aot_view' -or $guarded -match 'rt.memory\(\).aot_'){throw 'Reviewed instrumentation transformation failed'}
$bad=@(
    (Unit 'rt.memory().load32(0);'),
    (Unit 'rt . memory().aot_load32(0);'),
    (Unit 'rt.memory().aot_load_word_left(0,0);'),
    (Unit 'rt.memory().aot_load32(0); aot_mem . raw_pointer(0,4);'),
    (Unit 'rt.memory().copy_out(0,{});'),
    (Unit 'ctx.gpr[2]=0;'),
    ($good+$good)
)
foreach($source in $bad){
    [IO.File]::WriteAllText($inputFile,$source);[IO.File]::WriteAllText($outputFile,'unchanged sentinel')
    $refused=$false
    try{Write-SasGuardedUnit $inputFile $outputFile 'fixture'}catch{$refused=$true}
    if(-not $refused -or [IO.File]::ReadAllText($outputFile) -ne 'unchanged sentinel'){throw 'Unreviewed instrumentation path did not refuse before output mutation'}
}
[IO.File]::WriteAllText($inputFile,(Unit 'ctx.gpr[2]=4;'))
Write-SasGuardedUnit $inputFile $outputFile 'fixture' -AllowMemoryless
if([IO.File]::ReadAllText($outputFile) -notmatch 'SasAotMemoryGuard aot_mem\(raw_aot_view\)'){throw 'Explicit memoryless leaf instrumentation failed'}
foreach($source in $bad | Select-Object -Index 0,1,2,3,4,6){
    [IO.File]::WriteAllText($inputFile,$source);[IO.File]::WriteAllText($outputFile,'unchanged sentinel')
    $refused=$false
    try{Write-SasGuardedUnit $inputFile $outputFile 'fixture' -AllowMemoryless}catch{$refused=$true}
    if(-not $refused -or [IO.File]::ReadAllText($outputFile) -ne 'unchanged sentinel'){throw 'Memoryless opt-in weakened memory/signature refusal'}
}
Write-Output 'SAS instrumentation checks passed: reviewed transformation, explicit memoryless leaf, default rejection and unchanged unsafe-path refusals'
