# Упаковка Euler Whiteboard в setup.exe (Windows).
# Требует: собранный Release, windeployqt, NSIS (makensis).
# Пример:  ./scripts/package-win.ps1

param([switch]$SkipBuild)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root 'build/release'
$distDir  = Join-Path $buildDir 'dist'

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build-win.ps1') -Preset release
}

$euler = Join-Path $buildDir 'euler.exe'
if (-not (Test-Path $euler)) { throw "Не найден $euler" }

# windeployqt — раскладывает Qt DLL, включая Qt WebEngine
$qtbin = Join-Path $env:QTDIR 'bin'
$windeployqt = Get-Command windeployqt -ErrorAction SilentlyContinue
if (-not $windeployqt -and (Test-Path (Join-Path $qtbin 'windeployqt.exe'))) {
    $windeployqt = Join-Path $qtbin 'windeployqt.exe'
}
if (-not $windeployqt) { throw 'Не найден windeployqt. Сначала запустите build-win.ps1.' }
& $windeployqt --release --compiler-runtime $euler
if ($LASTEXITCODE -ne 0) { throw 'windeployqt завершился с ошибкой' }

# NSIS
$nsisDir = ([Environment]::GetFolderPath('ProgramFilesX86') + '/NSIS')
$makensis = Get-Command makensis -ErrorAction SilentlyContinue
if (-not $makensis -and (Test-Path (Join-Path $nsisDir 'makensis.exe'))) {
    $makensis = Join-Path $nsisDir 'makensis.exe'
}
if (-not $makensis) { throw 'Не найден makensis (NSIS)' }

New-Item -ItemType Directory -Force -Path $distDir | Out-Null
$nsi = Join-Path $PSScriptRoot '../packaging/windows/setup.nsi'

Push-Location (Split-Path $nsi -Parent)
try {
    & $makensis (Split-Path $nsi -Leaf)
    if ($LASTEXITCODE -ne 0) { throw 'makensis завершился с ошибкой' }
}
finally {
    Pop-Location
}

Write-Host "Готово: $distDir" -ForegroundColor Green
