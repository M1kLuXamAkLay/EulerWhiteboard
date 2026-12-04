# Упаковка Euler Whiteboard

## Что и куда ставится

`cmake --install` (и CPack поверх него) раскладывает:

| Источник | Назначение | Зачем |
|---|---|---|
| `euler` | `bin/euler` | Исполняемый файл |
| `web/` | `share/euler-whiteboard/web/` | Режим `--web-root`; единственный источник статики при `EULER_EMBED_WEB=OFF` |
| `packaging/euler-whiteboard.desktop` | `share/applications/` | Пункт меню, `Exec=euler`, `StartupWMClass=euler` |
| `packaging/icons/hicolor/<N>x<N>/apps/euler-whiteboard.png` | `share/icons/hicolor/` | Иконки 16…512 (генерируются `make icons`) |
| `README.md` | `share/doc/euler-whiteboard/` | Документация в пакете |

Статика ставится **всегда**, даже когда она вшита в qrc: это дешёвый (≈40 КБ)
fallback для отладки на пользовательской машине и режима правок без пересборки.

## CPack

`scripts/package.sh` собирает Release, гоняет `ctest`, вызывает `cpack` и
проверяет содержимое архивов. Генераторы: `TGZ` и `DEB` (Linux), `TGZ` (прочие
UNIX). Каталог вывода — `build/release/dist`, скрипт копирует всё в `dist/`
рядом с `SHA256SUMS`.

Зависимости `.deb` объявлены явно, `CPACK_DEBIAN_PACKAGE_SHLIBDEPS` добавляет
библиотеки по `ldd`:

```
libqt6webenginewidgets6 (>= 6.5), libqt6webenginecore6 (>= 6.5), libqt6webchannel6 (>= 6.5)
```

Архитектура берётся из `dpkg --print-architecture`, не хардкодится.

```sh
scripts/package.sh
# dist/euler-whiteboard-0.9.0-Linux-x86_64.tar.gz
# dist/euler-whiteboard_0.9.0_amd64.deb
# dist/SHA256SUMS
```

Проверка состава в `package.sh` — регрессионный тест, а не украшение: пакет без
`share/euler-whiteboard/web/js/page-ink.js` устанавливается и запускается, но
доска остаётся пустой, потому что ES-модуль не загрузился.

## Системный Qt vs переносимый бандл

**Системный Qt (то, что делают TGZ/DEB по умолчанию).** В пакет попадает только
`euler`; Qt, `QtWebEngineProcess` и его ресурсы приходят из дистрибутива. Это
самый надёжный вариант для Linux — WebEngine крайне чувствителен к версии ICU и
`QtWebEngineProcess`, и смешивать их с системными нельзя.

**Переносимый каталог / AppImage.** Копировать нужно не только библиотеки:

```
QtWebEngineProcess            (libexec, обычно <prefix>/libexec)
resources/qtwebengine_resources.pak
resources/qtwebengine_resources_100p.pak
resources/qtwebengine_resources_200p.pak
resources/icudtl.dat
translations/qtwebengine_locales/*.pak
```

Если забыть `icudtl.dat` или `*.pak`, приложение открывается белым окном без
единой ошибки в консоли. Рабочая схема — `linuxdeploy` + `linuxdeploy-plugin-qt`:

```sh
QMAKE=$(command -v qmake6) \
linuxdeploy --appdir AppDir --plugin qt \
           --executable build/release/euler \
           --desktop-file packaging/euler-whiteboard.desktop \
           --icon-file packaging/icons/hicolor/256x256/apps/euler-whiteboard.png
linuxdeploy-plugin-appimage --appdir AppDir
```

После сборки AppDir обязательно проверьте, что `QtWebEngineProcess` лежит в
`AppDir/usr/libexec` (плагин иногда кладёт его в `usr/bin`) и что
`qt.conf` указывает на `usr/lib`, `usr/plugins`, `usr/resources`.

## Windows и macOS

- Windows: `windeployqt --webenginewidgets --release euler.exe`. Каталог
  `resources/` и `translations/qtwebengine_locales` обязательны; сборка MSVC —
  `-DCMAKE_PREFIX_PATH=C:/Qt/6.9.0/msvc2022_64`.
- macOS: `macdeployqt euler.app -qmldir=...`. Для WebEngine нужен
  `QtWebEngineCore.framework` целиком плюс `Resources/qtwebengine_resources*.pak`.

## Чеклист перед релизом

1. `make` — 19 C++ + 11 JS + 8 статических проверок веб-слоя.
2. `make asan` — без единого отчёта санитайзеров.
3. `make cmake-lint` — состав qrc совпадает с `web/`, install/CPack
   конфигурируются на машине без Qt.
4. `scripts/build.sh release --test` — `ctest` зелёный.
5. `scripts/package.sh` — состав архивов проверен, `SHA256SUMS` записан.
6. Установка `.deb` на чистой системе:

   ```sh
   sudo dpkg -i dist/euler-whiteboard_0.9.0_amd64.deb
   euler --version
   xdg-open .   # иконка в меню на месте
   ```

7. Ручной прогон на планшете: давление меняет толщину, наклон — ширину
   фолмастера, ластик стирает только в радиусе, Undo/Redo после сохранения.
