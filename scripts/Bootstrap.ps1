$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$manifest = Get-Content "$root/dependencies.json" -Raw | ConvertFrom-Json
foreach ($name in 'git','7z') {
    if (-not (Get-Command $name -ErrorAction SilentlyContinue)) { throw "Install $name first" }
}
New-Item -ItemType Directory -Force "$root/tools/downloads","$root/external" | Out-Null
foreach ($tool in $manifest.tools) {
    $archive = Join-Path "$root/tools/downloads" $tool.archive
    if (-not (Test-Path -LiteralPath $archive)) { Invoke-WebRequest $tool.url -OutFile $archive }
    if ((Get-FileHash -LiteralPath $archive).Hash -ne $tool.sha256) { throw "Checksum mismatch: $archive" }
    & 7z x $archive "-o$root/tools" -y
    if ($LASTEXITCODE -ne 0) { throw 'Tool extraction failed' }
}
foreach ($dependency in $manifest.framework,$manifest.decryptor,$manifest.at3_standalone) {
    $target = Join-Path $root $dependency.directory
    if (-not (Test-Path -LiteralPath $target)) {
        & git init $target
        if ($LASTEXITCODE -ne 0) { throw 'Dependency init failed' }
        & git -C $target remote add origin $dependency.url
        if ($LASTEXITCODE -ne 0) { throw 'Dependency remote setup failed' }
        & git -C $target fetch --depth 1 origin $dependency.commit
        if ($LASTEXITCODE -ne 0) { throw 'Dependency fetch failed' }
        & git -C $target checkout --detach FETCH_HEAD
        if ($LASTEXITCODE -ne 0) { throw 'Dependency checkout failed' }
    }
    if ((& git -C $target rev-parse HEAD) -ne $dependency.commit) { throw "Wrong dependency revision: $target" }
    if ($dependency.patch) {
        $patch = Join-Path $root $dependency.patch
        & git -C $target apply --reverse --check $patch 2>$null
        if ($LASTEXITCODE -ne 0) {
            & git -C $target apply --check $patch
            if ($LASTEXITCODE -ne 0) { throw 'Patch conflicts with dependency source' }
            & git -C $target apply $patch
            if ($LASTEXITCODE -ne 0) { throw 'Patch application failed' }
        }
    }
}
