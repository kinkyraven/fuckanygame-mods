param(
    [Parameter(Mandatory = $true)][string]$GameRoot
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$game = (Resolve-Path -LiteralPath $GameRoot).Path
$exe = Join-Path $game 'bin/x64/Cyberpunk2077.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Select the Cyberpunk 2077 game root.' }
if ((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ne '2.31') { throw 'This mod is checked against Cyberpunk 2077 2.31.' }
if (Get-Process -Name Cyberpunk2077 -ErrorAction SilentlyContinue) { throw 'Close Cyberpunk 2077 before installing.' }

$out = Join-Path $repo 'target/cyberpunk-2077'
$downloads = Join-Path $out 'dependencies'
New-Item -ItemType Directory -Force -Path $downloads | Out-Null
function Get-VerifiedDownload([string]$Url, [string]$Path, [string]$Hash) {
    if ((Test-Path -LiteralPath $Path -PathType Leaf) -and
        (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLower() -eq $Hash) {
        return $Path
    }
    $partial = "$Path.part"
    try {
        Invoke-WebRequest -Uri $Url -OutFile $partial -UseBasicParsing
        if ((Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash.ToLower() -ne $Hash) {
            throw "Checksum mismatch: $Path"
        }
        Move-Item -LiteralPath $partial -Destination $Path -Force
    } finally {
        if (Test-Path -LiteralPath $partial -PathType Leaf) { Remove-Item -LiteralPath $partial }
    }
    return $Path
}
$red4ext = Get-VerifiedDownload 'https://github.com/wopss/RED4ext/releases/download/v1.30.0/red4ext-1.30.0.zip' "$downloads/red4ext-1.30.0.zip" '3a72225c9d2c46c99f4a4159d952b9d24366357c2423eb7ea255c84e9e11c0b0'
$redscript = Get-VerifiedDownload 'https://github.com/jac3km4/redscript/releases/download/v0.5.31/redscript-v0.5.31-windows.zip' "$downloads/redscript-v0.5.31-windows.zip" '799bbd88863f6728616f8d723c941ea15dff71ed5bbfd50c525f0d39ea0bf46b'
$compiler = Get-VerifiedDownload 'https://github.com/jac3km4/redscript/releases/download/v0.5.31/redscript-cli.exe' "$out/redscript-cli.exe" 'cdcbed2e0c943322bbcbbac4a9c62ef29adc5620e4b0934f0d2a31a8282b5b62'
& "$PSScriptRoot/check-scripts.ps1" -VanillaCache "$game/r6/cache/final.redscripts" -Compiler $compiler
if ($LASTEXITCODE) { throw 'Script check failed.' }
& "$PSScriptRoot/package.ps1"
if ($LASTEXITCODE) { throw 'Package build failed.' }
$version = (Get-Content -LiteralPath "$PSScriptRoot/mod.json" -Raw | ConvertFrom-Json).version
$archives = @($red4ext, $redscript, "$PSScriptRoot/dist/cyberpunk-2077-$version.zip")
$run = Join-Path $out ("installs/" + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fffffff'))
$stage = Join-Path $run 'stage'
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
$planned = [System.Collections.Generic.List[object]]::new()
$seen = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)

# Stage and validate every path before writing anything in the game folder.
foreach ($archive in $archives) {
    $zip = [System.IO.Compression.ZipFile]::OpenRead($archive)
    try {
        foreach ($entry in $zip.Entries) {
            $relative = $entry.FullName
            if ($relative.EndsWith('/')) { continue }
            if ($relative.Contains('\') -or $relative.Contains(':') -or $relative.StartsWith('/') -or
                @($relative.Split('/') | Where-Object { $_ -in @('', '.', '..') }).Count -gt 0) {
                throw "Invalid archive path: $relative"
            }
            $destination = [System.IO.Path]::GetFullPath((Join-Path $game $relative))
            if (!$destination.StartsWith($game.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -or !$seen.Add($relative)) {
                throw "Conflicting archive path: $relative"
            }
            if (Test-Path -LiteralPath $destination -PathType Container) {
                throw "A directory occupies the file destination: $relative"
            }
            $source = Join-Path $stage $relative
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $source) | Out-Null
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $source)
            $planned.Add([pscustomobject]@{
                path = $relative
                sha256 = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLower()
                backup = Test-Path -LiteralPath $destination -PathType Leaf
            })
        }
    } finally { $zip.Dispose() }
}

# Preserve the originals before the first replacement. Failed copies roll back.
foreach ($file in $planned) {
    if ($file.backup) {
        $backup = Join-Path "$run/game-files" $file.path
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $backup) | Out-Null
        Copy-Item -LiteralPath (Join-Path $game $file.path) -Destination $backup
    }
}
Copy-Item -LiteralPath "$game/r6/cache/final.redscripts" -Destination "$run/final.redscripts"
$written = [System.Collections.Generic.List[object]]::new()
try {
    foreach ($file in $planned) {
        $destination = Join-Path $game $file.path
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
        $written.Add($file)
        Copy-Item -LiteralPath (Join-Path $stage $file.path) -Destination $destination -Force
        if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLower() -ne $file.sha256) {
            throw "Installed file mismatch: $($file.path)"
        }
    }
    $receipt = [ordered]@{ gameRoot = $game; version = $version; files = @($planned.ToArray()) }
    $receipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$run/receipt.json" -Encoding UTF8
} catch {
    foreach ($file in $written) {
        $destination = Join-Path $game $file.path
        if ($file.backup) {
            Copy-Item -LiteralPath (Join-Path "$run/game-files" $file.path) -Destination $destination -Force
        } elseif (Test-Path -LiteralPath $destination -PathType Leaf) {
            Remove-Item -LiteralPath $destination
        }
    }
    throw
}
Write-Output "Installed RED4ext 1.30.0, redscript 0.5.31, and SexMods $version."
Write-Output "Receipt and originals: $run"
Write-Output "FEG package: $PSScriptRoot/dist/cyberpunk-2077-$version.anymod"
