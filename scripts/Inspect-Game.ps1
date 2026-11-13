param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$private = Join-Path $root 'local'
$inputDir = Join-Path $private 'input'
$reports = Join-Path $private 'reports'
New-Item -ItemType Directory -Force $inputDir,$reports | Out-Null
$iso = Get-Item -LiteralPath $IsoPath
& 7z l -slt $iso.FullName | Set-Content (Join-Path $reports 'iso-list.txt')
if ($LASTEXITCODE -ne 0) { throw 'ISO listing failed' }
& 7z x $iso.FullName "-o$inputDir" 'PSP_GAME\PARAM.SFO' 'PSP_GAME\SYSDIR\EBOOT.BIN' 'PSP_GAME\SYSDIR\BOOT.BIN' 'PSP_GAME\USRDIR\module\*' -y
if ($LASTEXITCODE -ne 0) { throw 'Extraction failed' }
$files = @(Get-ChildItem $inputDir -File -Recurse | ForEach-Object {
    $bytes = [IO.File]::ReadAllBytes($_.FullName)
    $offset = 0
    if ([Text.Encoding]::ASCII.GetString($bytes,0,4) -eq '~SCE') {
        $offset = [BitConverter]::ToUInt32($bytes,4)
    }
    $psp = $offset + 0xD4 -le $bytes.Length -and [Text.Encoding]::ASCII.GetString($bytes,$offset,4) -eq '~PSP'
    [ordered]@{
        path = [IO.Path]::GetRelativePath($inputDir,$_.FullName)
        size = $_.Length
        sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
        magic = [Convert]::ToHexString($bytes[0..15])
        allZero = -not ($bytes | Where-Object { $_ -ne 0 } | Select-Object -First 1)
        pspHeaderOffset = $(if ($psp) { $offset } else { $null })
        moduleName = $(if ($psp) { [Text.Encoding]::ASCII.GetString($bytes,$offset+10,28).TrimEnd([char]0) } else { $null })
        encryptionTag = $(if ($psp) { '0x{0:X8}' -f [BitConverter]::ToUInt32($bytes,$offset+0xD0) } else { $null })
    }
})
$sfo = [IO.File]::ReadAllBytes((Join-Path $inputDir 'PSP_GAME/PARAM.SFO'))
if ([Convert]::ToHexString($sfo[0..3]) -ne '00505346') { throw 'Invalid SFO magic' }
$keys = [BitConverter]::ToUInt32($sfo,8)
$values = [BitConverter]::ToUInt32($sfo,12)
$count = [BitConverter]::ToUInt32($sfo,16)
$metadata = [ordered]@{}
for ($i = 0; $i -lt $count; $i++) {
    $entry = 20 + 16*$i
    $keyStart = $keys + [BitConverter]::ToUInt16($sfo,$entry)
    $keyEnd = $keyStart
    while ($keyEnd -lt $sfo.Length -and $sfo[$keyEnd] -ne 0) { $keyEnd++ }
    $key = [Text.Encoding]::UTF8.GetString($sfo,$keyStart,$keyEnd-$keyStart)
    $format = [BitConverter]::ToUInt16($sfo,$entry+2)
    $length = [BitConverter]::ToUInt32($sfo,$entry+4)
    $valueStart = $values + [BitConverter]::ToUInt32($sfo,$entry+12)
    $metadata[$key] = if ($format -eq 0x404) { [BitConverter]::ToUInt32($sfo,$valueStart) } else { [Text.Encoding]::UTF8.GetString($sfo,$valueStart,$length).TrimEnd([char]0) }
}
[ordered]@{
    isoSize = $iso.Length
    isoSha256 = (Get-FileHash -LiteralPath $iso.FullName -Algorithm SHA256).Hash
    metadata = $metadata
    files = $files
    note = 'Encrypted headers and disc inventory only; imports and code coverage require decrypted ELF/PRX. No execution performed.'
} | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $reports 'game-inventory.json')
Get-Content (Join-Path $reports 'game-inventory.json')
