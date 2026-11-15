function Write-SasGuardedUnit([string]$InputPath,[string]$OutputPath,[string]$UnitName,[switch]$AllowMemoryless) {
    if($UnitName -notmatch '^[a-zA-Z_][a-zA-Z0-9_]*$'){throw 'Invalid guarded unit name'}
    $generated=[IO.File]::ReadAllText($InputPath)
    $name=[regex]::Escape($UnitName)
    $pattern='(?s)(void '+$name+'_entry\([^\{]+GuestMemory::AotFastView &)aot_mem(\) \{)(.*?)(?=\nvoid '+$name+'\()'
    $matchesFound=[regex]::Matches($generated,$pattern)
    if($matchesFound.Count -ne 1){throw 'Unreviewed generated entry signature/count'}
    $entry=$matchesFound[0]
    $body=$entry.Groups[3].Value.Replace('rt.memory().aot_','aot_mem.aot_').Replace('&aot_mem','&raw_aot_view')
    if($body -match '\brt\s*\.\s*memory\s*\('){throw 'Unreviewed generated entry memory path'}
    $methods=@([regex]::Matches($body,'\baot_mem\s*\.\s*([a-zA-Z0-9_]+)') | ForEach-Object {$_.Groups[1].Value} | Sort-Object -Unique)
    if(((-not $methods.Count) -and -not $AllowMemoryless) -or @($methods | Where-Object {$_ -notin @('aot_load8','aot_load16','aot_load32','aot_store8','aot_store16','aot_store32')}).Count){throw 'Unreviewed AOT view operation'}
    $replacement=$entry.Groups[1].Value+'raw_aot_view'+$entry.Groups[2].Value+"`n    ff4::SasAotMemoryGuard aot_mem(raw_aot_view);"+$body
    $guarded=$generated.Substring(0,$entry.Index)+$replacement+$generated.Substring($entry.Index+$entry.Length)
    [IO.File]::WriteAllText($OutputPath,("#include `"sas-aot-memory-guard.hpp`"`n"+$guarded),[Text.UTF8Encoding]::new($false))
}
