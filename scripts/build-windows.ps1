# Build Lablee for Windows x64 and produce dist\Lablee-<version>-win64.zip with lablee.exe + Qt DLLs.
# Run from a "x64 Native Tools Command Prompt for VS" (or after vcvars64.bat) with Qt 6.4+ MSVC kit installed.
#   .\scripts\build-windows.ps1 -QtDir C:\Qt\6.8.1\msvc2022_64
param(
    [string]$QtDir = $env:QT_ROOT_DIR
)
$ErrorActionPreference = "Stop"
if (-not $QtDir) { throw "Pass -QtDir <path to Qt kit> or set QT_ROOT_DIR" }

$root  = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build-win"
$dist  = Join-Path $root "dist"
$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern '^project\(Lablee VERSION ([0-9.]+)').Matches[0].Groups[1].Value

cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtDir" -DLABLEE_BUILD_TESTS=OFF
cmake --build $build

$stage = Join-Path $dist "Lablee-$version-win64"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item (Join-Path $build "lablee.exe") $stage

& (Join-Path $QtDir "bin\windeployqt.exe") --release --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $stage "lablee.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

Compress-Archive -Path $stage -DestinationPath "$stage.zip" -Force
Write-Host "Built: $stage.zip"
