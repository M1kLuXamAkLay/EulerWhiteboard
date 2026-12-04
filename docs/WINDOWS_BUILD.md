# Сборка под Windows

Euler Whiteboard собирается под Windows только с Qt для MSVC 2022
(кит win64_msvc2022_64) и компонентами Qt WebEngine и Qt WebChannel.
Кит mingw_64 не подходит: Qt WebEngine под Windows поставляется только для MSVC.

## Необходимое окружение

1. Visual Studio 2022+ с нагрузкой "Разработка классических приложений на C++"
   (нужен cl.exe; на этой машине уже установлен VS 2026 Community).

2. Qt 6.5+ для MSVC 2022 с компонентами WebEngine и WebChannel.
   - Qt Maintenance Tool: добавить "MSVC 2022 64-bit", "Qt WebEngine", "Qt WebChannel".
   - Либо headless через aqtinstall:

        python -m aqt install-qt windows desktop 6.12.1 win64_msvc2022_64 -m qtwebengine qtwebchannel --outputdir C:/Qt

3. NSIS (makensis) для сборки setup.exe (уже установлен в C:/Program Files (x86)/NSIS).

## Сборка и запуск

    ./scripts/build-win.ps1 -Preset release    # конфигурация + сборка + тесты
    ./build/release/euler.exe                  # запуск приложения

## Сборка установщика setup.exe

    ./scripts/package-win.ps1                  # windeployqt + makensis

Артефакт: build/release/dist/EulerWhiteboard-0.9.0-setup.exe.

## Замечания

- Ядро чернил и веб-слой от Qt не зависят и проверяются отдельно:
  C++-тесты ядра (19), JS-кодек (11) и статическая проверка веб-слоя (8).
- Приложение требует OpenGL 3.3+; при программном рендеринге задайте
  QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu.
