# Builds SexMods.dll (Release) and writes both archives into dist\:
#   skyrim-se-<version>.anymod   mod.json, SexMods.dll and licences, for FAG's installer
#   skyrim-se-<version>.zip      DLL and licences under Data/SKSE/Plugins, for mod managers
# The version comes from mod.json. Build tree and vcpkg files: target\skyrim-se.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\vsenv.ps1"
if (-not $env:VCPKG_ROOT) { throw 'VCPKG_ROOT is not set. Add the vcpkg component to the Build Tools, or point it at a vcpkg clone.' }

$mod = $PSScriptRoot
$out = "$((Resolve-Path "$mod\..\..").Path)\target\skyrim-se"
$version = (Get-Content "$mod\mod.json" -Raw | ConvertFrom-Json).version

$env:VCPKG_DOWNLOADS = "$out\vcpkg\downloads"
New-Item -ItemType Directory -Force $env:VCPKG_DOWNLOADS | Out-Null

cmake -S $mod -B "$out\build" -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
    -DVCPKG_TARGET_TRIPLET=x64-windows-static `
    "-DVCPKG_INSTALL_OPTIONS=--x-buildtrees-root=$out\vcpkg\buildtrees;--x-packages-root=$out\vcpkg\packages"
if ($LASTEXITCODE) { throw 'CMake configure failed.' }
cmake --build "$out\build" --target SexMods
if ($LASTEXITCODE) { throw 'Build failed.' }

# Entry names are written by hand: Compress-Archive on Windows PowerShell 5.1
# stores backslashes, which FAG's package reader rejects.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
function New-Zip([string]$Path, [System.Collections.IDictionary]$Entries) {
    if (Test-Path $Path) { Remove-Item $Path }
    $zip = [System.IO.Compression.ZipFile]::Open($Path, 'Create')
    try {
        foreach ($name in $Entries.Keys) {
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $Entries[$name], $name) | Out-Null
        }
    } finally {
        $zip.Dispose()
    }
}

$dll = "$out\build\SexMods.dll"
$dist = "$mod\dist"
New-Item -ItemType Directory -Force $dist | Out-Null
New-Zip "$dist\skyrim-se-$version.anymod" ([ordered]@{
    'mod.json' = "$mod\mod.json"
    'SexMods.dll' = $dll
    'LICENSE' = "$mod\LICENSE"
    'THIRD-PARTY-NOTICES.txt' = "$mod\THIRD-PARTY-NOTICES.txt"
})
New-Zip "$dist\skyrim-se-$version.zip" ([ordered]@{
    'Data/SKSE/Plugins/SexMods.dll' = $dll
    'Data/SKSE/Plugins/SexMods/LICENSE' = "$mod\LICENSE"
    'Data/SKSE/Plugins/SexMods/THIRD-PARTY-NOTICES.txt' = "$mod\THIRD-PARTY-NOTICES.txt"
})

Get-Item $dll, "$dist\skyrim-se-$version.anymod", "$dist\skyrim-se-$version.zip" | Select-Object FullName, Length
# FAG's mods-catalog.json pins this hash; update it whenever the package changes.
"sha256 $((Get-FileHash "$dist\skyrim-se-$version.anymod" -Algorithm SHA256).Hash.ToLower())"
