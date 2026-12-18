param(
    [Parameter(Mandatory = $true)][string]$VanillaCache,
    [string]$Compiler
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$out = "$repo\target\cyberpunk-2077"
if (-not $Compiler) { $Compiler = "$out\redscript-cli.exe" }
if (-not (Test-Path -LiteralPath $Compiler -PathType Leaf)) { throw 'Download the redscript 0.5.31 CLI before checking scripts.' }
$expected = 'cdcbed2e0c943322bbcbbac4a9c62ef29adc5620e4b0934f0d2a31a8282b5b62'
if ((Get-FileHash -LiteralPath $Compiler -Algorithm SHA256).Hash.ToLower() -ne $expected) { throw 'Unexpected redscript compiler hash.' }
New-Item -ItemType Directory -Force $out | Out-Null
# Compile against an isolated copy, so the compiler can never write the game cache.
$cache = "$out\vanilla.redscripts"
Copy-Item -LiteralPath $VanillaCache -Destination $cache -Force
& $Compiler compile -s "$PSScriptRoot\scripts" -b $cache -o "$out\compiled.redscripts"
if ($LASTEXITCODE) { throw 'Redscript compilation failed.' }
& $Compiler lint -s "$PSScriptRoot\scripts" -b $cache
if ($LASTEXITCODE) { throw 'Redscript lint failed.' }
