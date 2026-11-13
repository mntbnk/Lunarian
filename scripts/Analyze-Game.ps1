$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'local/decrypted'
$reports = Join-Path $root 'local/reports'
New-Item -ItemType Directory -Force $out,$reports | Out-Null
$modules = @(
    @{ Name='main'; Input='PSP_GAME/SYSDIR/EBOOT.BIN' },
    @{ Name='psmf'; Input='PSP_GAME/USRDIR/module/psmf.prx' },
    @{ Name='libpsmfplayer'; Input='PSP_GAME/USRDIR/module/libpsmfplayer.prx' }
)
$failures = @()
foreach ($module in $modules) {
    $payload = Join-Path $out "$($module.Name).payload"
    & "$root/build/decryptor/decrypt-prx.exe" "$root/local/input/$($module.Input)" $payload
    if ($LASTEXITCODE -ne 0) { throw "Decrypt failed: $($module.Name)" }
    $bytes = [IO.File]::ReadAllBytes($payload)
    $elf = Join-Path $out "$($module.Name).elf"
    if ($bytes[0] -eq 0x1f -and $bytes[1] -eq 0x8b) {
        $inputStream = [IO.File]::OpenRead($payload)
        $gzip = [IO.Compression.GZipStream]::new($inputStream,[IO.Compression.CompressionMode]::Decompress)
        $outputStream = [IO.File]::Create($elf)
        try { $gzip.CopyTo($outputStream) } finally { $outputStream.Dispose(); $gzip.Dispose(); $inputStream.Dispose() }
    } elseif ([Convert]::ToHexString($bytes[0..3]) -eq '7F454C46') {
        [IO.File]::WriteAllBytes($elf,$bytes)
    } else { throw 'Unsupported payload compression; do not treat as ELF' }
    # Remove stale success reports before an analyzer attempt that can fail.
    foreach ($suffix in '.json','_imports.csv','_function_seeds.csv','_functions_auto.csv') {
        $stale = Join-Path $reports ($module.Name + $suffix)
        if (Test-Path -LiteralPath $stale) { Remove-Item -LiteralPath $stale }
    }
    & "$root/build/framework/psp_analyze.exe" $elf "$reports/$($module.Name).json"
    if ($LASTEXITCODE -ne 0) {
        $failures += $module.Name
        continue
    }
    $report = Get-Content "$reports/$($module.Name).json" -Raw | ConvertFrom-Json
    if (-not $report.module) { throw "Module metadata not found: $($module.Name)" }
}
if ($failures.Count) { throw "Analysis incomplete for: $($failures -join ', '). See analyzer errors; no success reports were retained for those modules." }
