# Сборка Euler Whiteboard под Windows (MSVC + Qt 6).
# Требования:
#   - Qt 6.5+ для MSVC 2022 (кит win64_msvc2022_64) с WebEngineWidgets и WebChannel
#   - Visual Studio 2022+ с нагрузкой "Разработка классических приложений на C++"
#   - CMake и Ninja (обычно в C:/Qt/Tools)
#
# Пример:  ./scripts/build-win.ps1 -Preset release

param(
    [ValidateSet('debug', 'release', 'dev')]
    [string]$Preset = 'release'
)

$ErrorActionPreference = 'Stop'

function Find-QtDir {
    if ($env:QTDIR -and (Test-Path (Join-Path $env:QTDIR 'lib/cmake/Qt6/Qt6Config.cmake'))) {
        return $env:QTDIR
    }
    foreach ($root in @('C:/Qt')) {
        if (Test-Path $root) {
            foreach ($ver in (Get-ChildItem $root -Directory | Sort-Object Name -Descending)) {
                $kit = Join-Path $ver.FullName 'msvc2022_64'
                if (Test-Path (Join-Path $kit 'lib/cmake/Qt6/Qt6Config.cmake')) { return $kit }
            }
        }
    }
    throw 'Не найден Qt для MSVC 2022 (msvc2022_64). Установите Qt WebEngine/WebChannel для MSVC.'
}

function Find-Vcvars {
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($vs) { return (Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat') }
    }
    throw 'Не найден Visual Studio с инструментами C++.'
}

function Find-Tool {
    param([string]$Name, [string[]]$Fallback)
    $c = Get-Command $Name -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    foreach ($f in $Fallback) { if (Test-Path $f) { return $f } }
    throw "Не найден $Name."
}

$QtDir  = Find-QtDir
$vcvars = Find-Vcvars
$cmake  = Find-Tool 'cmake' @('C:/Qt/Tools/CMake_64/bin/cmake.exe')
$ninja  = Find-Tool 'ninja' @('C:/Qt/Tools/Ninja/ninja.exe')

Write-Host "Qt:     $QtDir"    -ForegroundColor Green
Write-Host "vcvars: $vcvars"
Write-Host "cmake:  $cmake"
Write-Host "ninja:  $ninja"

if (-not (Test-Path (Join-Path $QtDir 'lib/cmake/Qt6WebEngineWidgets'))) {
    throw "В Qt ($QtDir) нет WebEngineWidgets. Установите компонент Qt WebEngine для MSVC 2022."
}
if (-not (Test-Path (Join-Path $QtDir 'lib/cmake/Qt6WebChannel'))) {
    throw "В Qt ($QtDir) нет WebChannel. Установите компонент Qt WebChannel для MSVC 2022."
}

# Перенос окружения MSVC (vcvars64) в текущий процесс
$envLines = cmd /c ('call "' + $vcvars + '" >nul 2>&1 && set')
foreach ($line in $envLines) {
    if ($line -match '^([^=]+)=(.*)$') {
        Set-Item -Path ('Env:' + $Matches[1]) -Value $Matches[2] -ErrorAction SilentlyContinue
    }
}

$env:QTDIR = $QtDir
$env:CMAKE_PREFIX_PATH = $QtDir
$env:Path = (Split-Path $cmake -Parent) + ';' + (Split-Path $ninja -Parent) + ';' + $env:Path

$root = Split-Path -Parent $PSScriptRoot

Push-Location $root
try {
    Write-Host "Конфигурация пресета: $Preset"
    & $cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw 'Ошибка cmake --preset' }

    Write-Host 'Сборка...'
    & $cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { throw 'Ошибка сборки' }

    Write-Host 'Тесты...'
    & ctest --test-dir (Join-Path $root ('build/' + $Preset)) --output-on-failure
}
finally {
    Pop-Location
}

Write-Host "Готово: build/$Preset/euler.exe" -ForegroundColor Green
