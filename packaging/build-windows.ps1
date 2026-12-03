param(
    [Parameter(Mandatory = $true)]
    [string]$QtDir,
    [string]$BuildDir = "build-windows",
    [string]$DistDir = "dist",
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (!(Test-Path $QtDir)) {
    throw "Qt directory not found: $QtDir"
}

cmake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64 `
    -DCMAKE_PREFIX_PATH="$QtDir"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build $BuildDir --config $Config
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$exe = Join-Path $BuildDir "$Config\digital-dashboard.exe"
if (!(Test-Path $exe)) {
    throw "Executable not found: $exe"
}

New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
$distExe = Join-Path $DistDir "digital-dashboard.exe"
Copy-Item $exe $distExe -Force

$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (!(Test-Path $windeployqt)) {
    throw "windeployqt not found: $windeployqt"
}

& $windeployqt --release --compiler-runtime --qmldir (Join-Path $root "qml") $distExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host ""
Write-Host "Готово."
Write-Host "Запуск: $(Join-Path $root $DistDir)\digital-dashboard.exe"
Write-Host "CLI:    $(Join-Path $root $DistDir)\digital-dashboard.exe --sync"
