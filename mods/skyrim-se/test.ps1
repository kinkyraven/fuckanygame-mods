# Builds and runs the C++ tests.
# Needs no vcpkg and no CommonLibSSE-NG. Build tree: target\skyrim-se\tests.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\vsenv.ps1"

$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = "$repo\target\skyrim-se\tests"

cmake -S $PSScriptRoot -B $build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSEXMODS_BUILD_PLUGIN=OFF
if ($LASTEXITCODE) { throw 'CMake configure failed.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Build failed.' }

& "$build\fag_stim_test.exe"
if ($LASTEXITCODE) { throw 'fag_stim_test failed.' }
& "$build\rules_test.exe"
if ($LASTEXITCODE) { throw 'rules_test failed.' }
& "$build\optional_events_test.exe"
if ($LASTEXITCODE) { throw 'optional_events_test failed.' }
