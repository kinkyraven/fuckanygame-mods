# Builds the DLL and both archives. No files are copied to the game folder.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\vsenv.ps1"
$mod = $PSScriptRoot
$repo = (Resolve-Path "$mod\..\..").Path
$out = "$repo\target\cyberpunk-2077"
$version = (Get-Content "$mod\mod.json" -Raw | ConvertFrom-Json).version

cmake -S $mod -B "$out\build" -G Ninja -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE) { throw 'CMake configure failed.' }
cmake --build "$out\build" --target SexMods rules_test load_test
if ($LASTEXITCODE) { throw 'Build failed.' }
ctest --test-dir "$out\build" --output-on-failure
if ($LASTEXITCODE) { throw 'Cyberpunk rules tests failed.' }

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
function New-Zip([string]$Path, [System.Collections.IDictionary]$Entries) {
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path }
    $zip = [System.IO.Compression.ZipFile]::Open($Path, 'Create')
    try {
        foreach ($name in $Entries.Keys) {
            $entry = $zip.CreateEntry($name, [System.IO.Compression.CompressionLevel]::Optimal)
            $entry.LastWriteTime = [DateTimeOffset]::new(2026, 10, 12, 0, 0, 0, [TimeSpan]::Zero)
            $stream = $entry.Open()
            try {
                $source = [System.IO.File]::OpenRead($Entries[$name])
                try { $source.CopyTo($stream) } finally { $source.Dispose() }
            } finally { $stream.Dispose() }
        }
    } finally { $zip.Dispose() }
}

$dll = "$out\build\SexMods.dll"
$dist = "$mod\dist"
New-Item -ItemType Directory -Force $dist | Out-Null
$files = [ordered]@{
    'SexMods.dll' = $dll
    'scripts/Natives.reds' = "$mod\scripts\Natives.reds"
    'scripts/Tracker.reds' = "$mod\scripts\Tracker.reds"
    'scripts/Hooks.reds' = "$mod\scripts\Hooks.reds"
    'LICENSE' = "$mod\LICENSE"
    'THIRD-PARTY-NOTICES.txt' = "$mod\THIRD-PARTY-NOTICES.txt"
}
$anymod = [ordered]@{ 'mod.json' = "$mod\mod.json" }
$zip = [ordered]@{}
foreach ($name in $files.Keys) {
    $anymod[$name] = $files[$name]
    $zip["red4ext/plugins/SexMods/$name"] = $files[$name]
}
New-Zip "$dist\cyberpunk-2077-$version.anymod" $anymod
New-Zip "$dist\cyberpunk-2077-$version.zip" $zip
Get-Item $dll, "$dist\cyberpunk-2077-$version.anymod", "$dist\cyberpunk-2077-$version.zip" | Select-Object FullName, Length
"sha256 $((Get-FileHash "$dist\cyberpunk-2077-$version.anymod" -Algorithm SHA256).Hash.ToLower())"
exit 0
