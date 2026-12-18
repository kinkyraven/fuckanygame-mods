$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\vsenv.ps1"
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = "$repo\target\cyberpunk-2077\tests"
cmake -S $PSScriptRoot -B $build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSEXMODS_BUILD_PLUGIN=OFF
if ($LASTEXITCODE) { throw 'CMake configure failed.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Build failed.' }
ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE) { throw 'Cyberpunk rules tests failed.' }
