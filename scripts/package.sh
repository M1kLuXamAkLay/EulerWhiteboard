#!/usr/bin/env bash
# Сборка и проверка дистрибутивов: dist/*.tar.gz и dist/*.deb.
#
#   scripts/package.sh            — Release-сборка, тесты, CPack, проверка состава
#   scripts/package.sh --skip-test
#
# Проверка состава — не формальность: qrc собирается глобом по web/, и раньше
# рассинхронизация списка файлов давала работающий на вид пакет, который падал
# на 404 ES-модулей уже у пользователя.
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

SKIP_TEST=0
for arg in "$@"; do
    case "$arg" in
        --skip-test) SKIP_TEST=1 ;;
        *) echo "неизвестный флаг: $arg" >&2; exit 2 ;;
    esac
done

BUILD_DIR="$ROOT/build/release"
DIST="$ROOT/dist"

if [ "$SKIP_TEST" = 1 ]; then
    "$ROOT/scripts/build.sh" release
else
    "$ROOT/scripts/build.sh" release --test
fi

echo "==> cpack"
( cd "$BUILD_DIR" && cpack )

rm -rf "$DIST"
mkdir -p "$DIST"
find "$BUILD_DIR" -maxdepth 2 -type f \( -name '*.tar.gz' -o -name '*.deb' \) -exec cp {} "$DIST/" \;

fail() { echo "ПРОВАЛ: $*" >&2; exit 1; }

TGZ="$(find "$DIST" -maxdepth 1 -name '*.tar.gz' | head -1)"
[ -n "$TGZ" ] || fail "не найден .tar.gz"
echo "==> проверяю $(basename "$TGZ")"
listing="$(tar -tzf "$TGZ" | sed 's|^[^/]*/||')"

for path in \
    bin/euler \
    share/applications/euler-whiteboard.desktop \
    share/icons/hicolor/256x256/apps/euler-whiteboard.png \
    share/euler-whiteboard/web/index.html \
    share/euler-whiteboard/web/js/app.js \
    share/euler-whiteboard/web/js/page-ink.js \
    share/euler-whiteboard/web/js/tools.js \
    share/euler-whiteboard/web/fonts/handjet-cyrillic-400.woff2
do
    printf '%s\n' "$listing" | grep -qx -- "$path" || fail "в архиве нет $path"
done

DEB="$(find "$DIST" -maxdepth 1 -name '*.deb' | head -1)"
if [ -n "$DEB" ]; then
    echo "==> проверяю $(basename "$DEB")"
    if command -v dpkg-deb >/dev/null; then
        # dpkg-deb --contents пишет в stdout через внутренний tar; если положить
        # результат прямо в `| grep -q`, grep закрывает пайп на первом совпадении,
        # tar получает SIGPIPE и dpkg-deb падает с ненулевым кодом — с pipefail
        # это выглядит как провал проверки, хотя файл в пакете есть. Поэтому
        # сначала получаем полный листинг в переменную, потом грепаем её.
        deb_listing="$(dpkg-deb --contents "$DEB")"
        printf '%s\n' "$deb_listing" | grep -q 'usr/bin/euler'            || fail "в .deb нет usr/bin/euler"
        printf '%s\n' "$deb_listing" | grep -q 'euler-whiteboard.desktop' || fail "в .deb нет .desktop"
        dpkg-deb -f "$DEB" Depends
    else
        echo "    dpkg-deb нет — пропускаю разбор .deb"
    fi
fi

echo "==> контрольные суммы"
( cd "$DIST" && sha256sum ./* > SHA256SUMS && cat SHA256SUMS )
echo "готово: $DIST"
