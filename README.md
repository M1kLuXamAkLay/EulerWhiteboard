# Euler Whiteboard

Настольная доска для перьевого ввода: фиксированные страницы A4 с каруселью,
давление и наклон пера, точечное стирание, Undo/Redo на уровне модели.
Ядро чернил — C++20, интерфейс — Qt6 WebEngine, пиксельный UI в духе Euler.SC.

Версия 0.9.0 (первый релиз-кандидат).

## Слои

| Слой | Файлы | Ответственность |
|---|---|---|
| Ядро | `src/ink/point.h`, `codec.*`, `document.*` | Формат провода (8 байт на точку), модель страницы, op-log для Undo/Redo, стирание по радиусу с bbox-префильтром |
| Хранилище | `src/app/DocumentStore.*` | Атомарная запись `.ewb` (JSON, `format: euler-whiteboard`) |
| Мост | `src/bridge/DocumentBridge.*` | `Q_PROPERTY` + `Q_INVOKABLE` c токенами и `actionFinished`, `QWebChannel` |
| Оболочка | `src/main.cpp`, `src/app/WebRoot.*`, `src/app/SchemeHandler.*` | Схема `euler://app/`, отдача статики из qrc или каталога, настройки WebEngine |
| Веб-UI | `web/` | `ink.js` — кодек и геометрия штриха, `page-ink.js` — canvas-слои и PointerEvents, `app.js` — сборка |

Кодек на проводе существует ровно в двух местах и оба сверяются golden-вектором:
`src/ink/codec.cpp` и `web/js/codec.js`. Домен (мм ⇄ 0.1 мм, зажим диапазонов)
живёт отдельно в `web/js/ink.js` и делегирует байтовую часть в `codec.js`.

## Зависимости

Qt 6.5+ с компонентами Core, Gui, Widgets, **WebEngineWidgets**, WebChannel;
CMake 3.21+, компилятор C++20 (GCC 12+/Clang 15+/MSVC 19.3x). Node — только для
проверок веб-слоя, в рантайм не входит.

```sh
# Debian / Ubuntu
sudo apt install build-essential cmake ninja-build qt6-base-dev \
                 qt6-webengine-dev qt6-webchannel-dev

# Fedora
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel \
                 qt6-qtwebengine-devel qt6-qtwebchannel-devel
```

## Сборка и запуск

```sh
make                      # быстрые проверки без Qt: C++ тесты, JS-кодек, веб-слой
scripts/build.sh release --test    # приложение + ctest
./build/release/euler
```

Отладочные режимы:

```sh
scripts/build.sh dev              # EULER_EMBED_WEB=OFF
./build/dev/euler --web-root web  # правки JS/CSS без пересборки
./build/debug/euler --devtools    # Chromium DevTools на :9222
```

Через CMake-пресеты: `cmake --preset release && cmake --build --preset release`
(`QTDIR` указывает на установленный Qt).

## Проверки

| Команда | Что проверяет |
|---|---|
| `make test` | 19 тестов ядра: кодек, границы страницы, Undo/Redo, стирание |
| `make js` | 11 тестов JS-кодека и склейки мм ⇄ провод + 8 статических проверок веб-слоя |
| `make asan` | те же C++ тесты под ASan/UBSan |
| `make lint` | `shellcheck` для `scripts/*.sh` |
| `make cmake-lint` | конфигурация CMakeLists.txt на заглушке Qt: состав qrc, install(), CPack |
| `ctest` в каталоге сборки | `euler_tests` + `euler_web` |

`tools/verify-web.mjs` ловит то, что иначе видно только в рантайме: ссылки на
несуществующие файлы, внешние URL (приложение обязано работать офлайн), inline
`<script>` против CSP, `getElementById` на отсутствующий id, битые woff2 и файлы
вне import-графа. qrc собирается глобом по `web/`, поэтому «забыть файл в
списке» больше нельзя — а забытые ранее `page-ink.js` и `tools.js` давали
молчаливый 404 ES-модуля уже на запущенном приложении.

## Данные

Документ — JSON `.ewb` (`format: euler-whiteboard`), точки в base64 по 8 байт:
`x u16 | y u16 | pressure u16 | tiltX i8 | tiltY i8` в единицах 0.1 мм,
little-endian. Хранится в `Documents` (см. `DocumentBridge::documentsDirectory`).
Запись атомарная: temp-файл + `rename`, версия формата проверяется при чтении.

## Упаковка

```sh
scripts/package.sh        # Release, тесты, CPack (TGZ + DEB), проверка состава, SHA256SUMS
```

Артефакты — в `dist/`. Подробности, зависимости `.deb` и переносимый бандл:
`docs/PACKAGING.md`.

## Ограничения

- Перьевой ввод опирается на PointerEvents: на X11 давление и наклон приходят
  от драйвера планшета (libinput), на Wayland — от композитора; при их
  отсутствии перо работает как мышь с фиксированным давлением 1.0.
- QtWebEngine требует OpenGL 3.3+; на программном рендеринге включайте
  `QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu"`.
- `.ewb` — только этот формат; экспорт в PDF/SVG не реализован.
