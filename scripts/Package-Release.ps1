param(
    [string]$Version = "1.0.0",
    [string]$OutputDir = "local\release",
    [int]$Jobs = 6,
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$DevkitBin = Join-Path $RepoRoot "tools\w64devkit\bin"
$Cmake = Join-Path $RepoRoot "tools\cmake-3.31.6-windows-x86_64\bin\cmake.exe"
$env:PATH = "$DevkitBin;$env:PATH"

if (-not $SkipBuild) {
    Write-Host "[Package-Release] Building framework, decryptor, launcher, and host runtime libraries ..."
    & (Join-Path $PSScriptRoot "Build-Framework.ps1")
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & (Join-Path $PSScriptRoot "Build-Decryptor.ps1")
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & (Join-Path $PSScriptRoot "Build-Launcher.ps1") -Jobs $Jobs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    $RunnerBuild = Join-Path $RepoRoot "build\runner"
    if (-not (Test-Path (Join-Path $RunnerBuild "CMakeCache.txt"))) {
        & (Join-Path $PSScriptRoot "Build-Runner.ps1") -Jobs $Jobs
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } else {
        & $Cmake --build $RunnerBuild --target ff4_recomp_host ff4_recomp_gpu ff4_recomp_audio ff4_recomp_movie at3_standalone psprecomp_core --parallel $Jobs
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
}

$OutFull = if ([System.IO.Path]::IsPathRooted($OutputDir)) { $OutputDir } else { Join-Path $RepoRoot $OutputDir }
$StageName = "Lunarian-v$Version-win64"
$StageDir = Join-Path $OutFull $StageName
$ZipPath = Join-Path $OutFull "$StageName.zip"

Remove-Item -Recurse -Force $StageDir, $ZipPath -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force `
    (Join-Path $StageDir "tools"), `
    (Join-Path $StageDir "runtime\include"), `
    (Join-Path $StageDir "toolchain"), `
    (Join-Path $StageDir "licenses") | Out-Null

# 1. Clean executables (zero game code)
Copy-Item (Join-Path $RepoRoot "build\launcher\Lunarian.exe") (Join-Path $StageDir "Lunarian.exe")
Copy-Item (Join-Path $RepoRoot "build\decryptor\decrypt-prx.exe") (Join-Path $StageDir "tools\decrypt-prx.exe")
Copy-Item (Join-Path $RepoRoot "build\framework\psp_recomp.exe") (Join-Path $StageDir "tools\psp_recomp.exe")

# 2. Prebuilt host runtime static libraries & framework headers (zero generated FF4 code)
$RunnerBuild = Join-Path $RepoRoot "build\runner"
$LibCopies = @(
    @("$RunnerBuild\libff4_recomp_host.a", "runtime\libff4_recomp_host.a"),
    @("$RunnerBuild\libff4_recomp_gpu.a", "runtime\libff4_recomp_gpu.a"),
    @("$RunnerBuild\libff4_recomp_audio.a", "runtime\libff4_recomp_audio.a"),
    @("$RunnerBuild\libff4_recomp_movie.a", "runtime\libff4_recomp_movie.a"),
    @("$RunnerBuild\libat3_standalone.a", "runtime\libat3_standalone.a"),
    @("$RunnerBuild\framework\libpsprecomp_core.a", "runtime\libpsprecomp_core.a")
)
foreach ($pair in $LibCopies) {
    if (-not (Test-Path $pair[0])) { throw "Missing required runtime library: $($pair[0])" }
    Copy-Item $pair[0] (Join-Path $StageDir $pair[1])
}

# Compile standalone runner_entry_stub.o (3-line main -> ff4_runner_main bridge)
& (Join-Path $DevkitBin "g++.exe") -O2 -std=c++20 -c (Join-Path $RepoRoot "runner\src\runner_entry_stub.cpp") `
    -o (Join-Path $StageDir "runtime\runner_entry_stub.o")
if ($LASTEXITCODE -ne 0) { throw "Failed compiling runner_entry_stub.o" }

Copy-Item -Recurse (Join-Path $RepoRoot "external\framework-1\include\psprecomp") `
    (Join-Path $StageDir "runtime\include\psprecomp")

# 3. Licenses & third-party notices
Copy-Item (Join-Path $RepoRoot "LICENSE") (Join-Path $StageDir "LICENSE")
Copy-Item (Join-Path $RepoRoot "THIRD_PARTY_NOTICES.md") (Join-Path $StageDir "THIRD_PARTY_NOTICES.md")
Copy-Item (Join-Path $RepoRoot "external\framework-4\third_party\at3_standalone\COPYING.LGPLv2.1") `
    (Join-Path $StageDir "licenses\at3_standalone-LGPLv2.1.txt")
Copy-Item (Join-Path $RepoRoot "external\pspdecrypt\LICENSE.TXT") `
    (Join-Path $StageDir "licenses\pspdecrypt-GPLv3.txt")

# 4. Portable build-tools setup script (invoked automatically by Lunarian.exe on first run if needed)
$ToolchainScript = @'
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$url = 'https://github.com/skeeto/w64devkit/releases/download/v2.5.0/w64devkit-x64-2.5.0.7z.exe'
$expectedSha = '7ac8f55befb93720f048f2c788704543fbc632c0164a8239ecbdefc9559481c5'
$archive = Join-Path $PSScriptRoot 'w64devkit-x64-2.5.0.7z.exe'
$gpp = Join-Path $PSScriptRoot 'w64devkit\bin\g++.exe'

if (Test-Path -LiteralPath $gpp) {
    Write-Host 'Portable build tools already installed!'
    exit 0
}
if (Test-Path -LiteralPath $archive) {
    $existingSha = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($existingSha -ne $expectedSha) {
        Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue
    }
}
if (-not (Test-Path -LiteralPath $archive)) {
    Write-Host 'Downloading portable build tools (w64devkit v2.5.0) ...'
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $archive
}
$actualSha = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
if ($actualSha -ne $expectedSha) {
    Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue
    throw "SHA-256 mismatch for w64devkit archive! Expected $expectedSha, got $actualSha"
}
Unblock-File -LiteralPath $archive -ErrorAction SilentlyContinue
Write-Host 'Extracting w64devkit into toolchain\w64devkit ...'
$proc = Start-Process -FilePath $archive -ArgumentList '-y' -WorkingDirectory $PSScriptRoot -Wait -PassThru -WindowStyle Hidden
if ($proc.ExitCode -ne 0) { throw "Self-extraction failed (exit $($proc.ExitCode))" }
if (-not (Test-Path -LiteralPath $gpp)) { throw 'Self-extraction finished without producing toolchain\w64devkit\bin\g++.exe' }
Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue
Write-Host 'Portable build tools ready!'
'@
Set-Content -Path (Join-Path $StageDir "toolchain\Setup-Toolchain.ps1") -Value $ToolchainScript -Encoding UTF8

# 5. Concise Quick-Start README inside the release bundle
$ReleaseReadme = @"
Lunarian v$Version (Windows x64)
================================
Final Fantasy IV: The Complete Collection — Native PC Recompilation

Legal Notice
------------
This package contains NO copyrighted game files, ISOs, firmware, keys, or
recompiled game executables. You must provide your own legally dumped PSP ISO
of Final Fantasy IV: The Complete Collection (USA, ULUS-10560).

Quick Start
-----------
1. Extract this zip anywhere on your PC.
2. Double-click Lunarian.exe.
3. Click "SELECT ISO & PLAY" and choose your own ULUS-10560 .iso file.
   First-time setup automatically downloads portable build tools if needed and
   builds your game locally; every launch after that is instant.

In-Game Controls
----------------
- R3 (Right Stick Click) / F10 : Open translucent PSP System Menu (Display, Audio, Boosts, Saves)
- F11 / Alt+Enter              : Toggle Borderless Fullscreen
- F3                           : Toggle Fast-Forward (2x / 4x / Uncapped)
- F12                          : Save Screenshot
- Supports XInput controllers and keyboard (Arrows/WASD, Z/Enter, X/Backspace)

Saves & Config
--------------
- Saves : data\ms0\PSP\SAVEDATA\ (also accessible via "Open Saves Folder" in the launcher or R3 menu)
- Config: data\ms0\lunarian.ini

Licenses
--------
See LICENSE, THIRD_PARTY_NOTICES.md, and licenses\ for full source & license terms.
"@
Set-Content -Path (Join-Path $StageDir "README.txt") -Value $ReleaseReadme -Encoding UTF8

# 6. Strict legal cleanliness audit (fail closed if ANY game data or generated code slipped in)
Write-Host "[Package-Release] Running legal cleanliness audit on $StageDir ..."
$ForbiddenExts = @(".iso", ".cso", ".elf", ".prx", ".bin", ".pmf", ".at3", ".png", ".sfo", ".4", ".all")
$ForbiddenNames = @("lunarian_runtime.exe", "ff4_recomp.exe", "libff4_recomp_generated.a", "generated_registry.cpp")
$AllFiles = Get-ChildItem -Recurse -File $StageDir
foreach ($f in $AllFiles) {
    $ext = $f.Extension.ToLowerInvariant()
    $name = $f.Name.ToLowerInvariant()
    if ($ForbiddenExts -contains $ext) {
        throw "LEGAL AUDIT FAILED: Forbidden game/asset extension '$ext' found: $($f.FullName)"
    }
    if (($ForbiddenNames -contains $name) -or ($name -like "generated_unit_*")) {
        throw "LEGAL AUDIT FAILED: Forbidden generated/game file found: $($f.FullName)"
    }
}
Write-Host ("[Package-Release] Audit PASSED ({0} clean files, zero game data/assets/generated code)." -f $AllFiles.Count)

# 7. Create release archive
Compress-Archive -Path "$StageDir\*" -DestinationPath $ZipPath -Force
$ZipInfo = Get-Item $ZipPath
$ZipSha = (Get-FileHash -LiteralPath $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Host ("[Package-Release] Packaged {0} ({1:N2} MiB)" -f $ZipPath, ($ZipInfo.Length / 1MB))
Write-Host "[Package-Release] SHA-256: $ZipSha"
