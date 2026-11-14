param([string]$GeneratedPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$framework = Join-Path $root 'external/framework-1'
$frameworkCommit = & git --no-optional-locks -C $framework rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $frameworkCommit -ne 'f6e7d415c7f447b934cc3865a31eb725f353d659') {
    throw 'Framework revision differs from the reviewed audio baseline'
}
& git --no-optional-locks -C $framework diff --quiet HEAD -- profiles/vcs/host/vcs_profile.cpp
if ($LASTEXITCODE -ne 0) { throw 'VCS profile differs from the reviewed revision' }
if (-not $GeneratedPath) { $GeneratedPath = Join-Path $root 'local/dev-resume-probe/generated.cpp' }
$profilePath = Join-Path $root 'external/framework-1/profiles/vcs/host/vcs_profile.cpp'
$generated = [IO.File]::ReadAllText((Resolve-Path -LiteralPath $GeneratedPath).Path)
$profile = [IO.File]::ReadAllText($profilePath)
$libraries = foreach ($library in @('sceSasCore','sceAtrac3plus','sceMpeg')) {
    $imports = @([regex]::Matches($generated,'"'+$library+'::0x([0-9A-F]{8})"') |
        ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
    $bindings = @([regex]::Matches($profile,'register_hle\("'+$library+'",\s*0x([0-9A-Fa-f]{8})u') |
        ForEach-Object { $_.Groups[1].Value.ToUpperInvariant() } | Sort-Object -Unique)
    $missing = @($imports | Where-Object { $_ -notin $bindings })
    [ordered]@{ library=$library; gameImportCount=$imports.Count; profileBindingCount=$bindings.Count;
        matchedCount=$imports.Count-$missing.Count; missing=$missing }
}
$report = [ordered]@{
    frameworkCommit=$frameworkCommit
    scope='Static literal-binding comparison against the pinned VCS profile; not runtime compatibility proof or FF4-linked capability.'
    libraries=@($libraries)
    note='Core host does not link the VCS profile. Behavior, parameters, data sources and failure paths need separate tests.'
}
$out = Join-Path $root 'local/reports/framework-audio-coverage.json'
New-Item -ItemType Directory -Force (Split-Path $out -Parent) | Out-Null
$report | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $out
$report | ConvertTo-Json -Depth 5
