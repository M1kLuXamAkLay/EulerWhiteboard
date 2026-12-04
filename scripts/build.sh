#!/usr/bin/env bash
# Сборка приложения на целевой ОС. Ядро (тесты без Qt) проверяется отдельно:
#   make            — C++ тесты + JS-тесты + проверка веб-слоя, без Qt
#
#   scripts/build.sh [debug|release|dev] [--test] [--package]
#
# debug   — Debug, qrc, тесты
# release — Release, qrc, strip (то, что уходит в пакет)
# dev     — Debug, веб-слой читается с диска (правки JS без пересборки)
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

CONFIG="${1:-release}"
case "$CONFIG" in
    debug|release|dev) ;;
    *) echo "неизвестная конфигурация: $CONFIG (debug|release|dev)" >&2; exit 2 ;;
esac
shift || true

RUN_TESTS=0
RUN_PACKAGE=0
for arg in "$@"; do
    case "$arg" in
        --test)    RUN_TESTS=1 ;;
        --package) RUN_PACKAGE=1 ;;
        *) echo "неизвестный флаг: $arg" >&2; exit 2 ;;
    esac
done

die() { echo "ошибка: $*" >&2; exit 1; }
note() { echo "==> $*"; }

# --------------------------------------------------------------- зависимости
command -v cmake >/dev/null || die "cmake не найден (нужен >= 3.21)"
cmake_version="$(cmake --version | head -1 | awk '{print $3}')"
note "cmake $cmake_version"

if command -v ninja >/dev/null; then
    GENERATOR="Ninja"
else
    GENERATOR="Unix Makefiles"
fi
note "генератор: $GENERATOR"

if command -v c++ >/dev/null || command -v g++ >/dev/null; then :; else
    die "C++ компилятор не найден (g++ >= 12 или clang++ >= 15)"
fi

# Qt6 ищется один раз тем же find_package, что и в проекте, — чтобы ошибка
# была внятной, а не «где-то в середине сборки».
# ВАЖНО: зондировать find_package в режиме `cmake -P` (скрипт без project())
# нельзя — импортируемые цели Qt6*Config.cmake дёргают add_library(), а он не
# scriptable без настоящего генератора. Поэтому пробник — настоящий мини-проект,
# который конфигурируется и сразу удаляется.
PROBE_DIR="$(mktemp -d)"
trap 'rm -rf "$PROBE_DIR"' EXIT
cat > "$PROBE_DIR/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.21)
project(euler_qt_probe LANGUAGES CXX)
find_package(Qt6 6.5 QUIET COMPONENTS Core Gui Widgets WebEngineWidgets WebChannel)
if(NOT Qt6_FOUND)
    message(FATAL_ERROR "Qt6 >= 6.5 не найден. Установите qt6-base-dev, qt6-webengine-dev, "
                        "qt6-webchannel-dev (Debian/Ubuntu) или задайте CMAKE_PREFIX_PATH.")
endif()
message(STATUS "Qt6 ${Qt6_VERSION} из ${Qt6_DIR}")
EOF
cmake -S "$PROBE_DIR" -B "$PROBE_DIR/build" -G "$GENERATOR" \
    -DCMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH:-}" >/dev/null || exit 1
rm -rf "$PROBE_DIR"
trap - EXIT

if command -v node >/dev/null; then
    note "node $(node --version) — JS-тесты доступны"
else
    note "node не найден: JS-тесты и цель check-web будут пропущены"
fi

# ------------------------------------------------------------------- сборка
BUILD_DIR="$ROOT/build/$CONFIG"
if [ "$CONFIG" = "dev" ]; then EMBED_WEB=OFF; else EMBED_WEB=ON; fi
note "конфигурирую $CONFIG → $BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" -G "$GENERATOR" \
    -DCMAKE_BUILD_TYPE="$CONFIG" \
    -DEULER_EMBED_WEB="$EMBED_WEB" \
    -DEULER_BUILD_TESTS=ON

note "собираю"
cmake --build "$BUILD_DIR" --parallel

if [ "$RUN_TESTS" = 1 ]; then
    note "тесты"
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

if [ "$RUN_PACKAGE" = 1 ]; then
    note "пакет"
    ( cd "$BUILD_DIR" && cpack )
fi

note "готово: $BUILD_DIR/euler"
if [ "$CONFIG" = "dev" ]; then
    note "запуск dev-режима: $BUILD_DIR/euler --web-root $ROOT/web"
fi
