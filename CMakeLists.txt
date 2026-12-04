cmake_minimum_required(VERSION 3.21)

project(euler_whiteboard
    VERSION 0.9.0
    DESCRIPTION "Euler Whiteboard — desktop whiteboard on Qt6 + WebEngine"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(EULER_BUILD_TESTS "Собирать тесты ядра (без Qt)" ON)
option(EULER_EMBED_WEB   "Вшивать веб-слой в бинарник (qrc)" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets WebEngineWidgets WebChannel)

qt_standard_project_setup()

# ---------------------------------------------------------------- приложение
qt_add_executable(euler
    src/main.cpp
    src/app/WebRoot.h            src/app/WebRoot.cpp
    src/app/SchemeHandler.h      src/app/SchemeHandler.cpp
    src/app/DocumentStore.h      src/app/DocumentStore.cpp
    src/bridge/DocumentBridge.h  src/bridge/DocumentBridge.cpp
    src/ink/point.h
    src/ink/codec.h              src/ink/codec.cpp
    src/ink/document.h           src/ink/document.cpp
    src/ink/export.h             src/ink/export.cpp
)

target_include_directories(euler PRIVATE src)

target_compile_definitions(euler PRIVATE
    EULER_VERSION="${PROJECT_VERSION}"
    QT_DISABLE_DEPRECATED_BEFORE=0x060000
)

target_link_libraries(euler PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::WebEngineWidgets Qt6::WebChannel)

if(MSVC)
    target_compile_options(euler PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(euler PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ------------------------------------------------------------------ веб-слой
# Состав qrc берётся из каталога web/ целиком, а не из рукописного списка: список
# рассинхронизировался с кодом (page-ink.js и tools.js в него не попадали, и
# приложение молча падало на 404 ES-модулей). CONFIGURE_DEPENDS заставляет
# CMake перегенерировать qrc при добавлении/удалении файла.
set(EULER_WEB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/web")

if(NOT EXISTS "${EULER_WEB_DIR}/index.html")
    message(FATAL_ERROR "web/index.html не найден — веб-слой отсутствует")
endif()

file(GLOB_RECURSE EULER_WEB_REL
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    RELATIVE "${EULER_WEB_DIR}"
    "${EULER_WEB_DIR}/*"
)
list(SORT EULER_WEB_REL)

set(EULER_WEB_ABS "")
foreach(rel IN LISTS EULER_WEB_REL)
    list(APPEND EULER_WEB_ABS "${EULER_WEB_DIR}/${rel}")
endforeach()

if(EULER_EMBED_WEB)
    qt_add_resources(euler "euler_web"
        PREFIX "/web"
        BASE   "${EULER_WEB_DIR}"
        FILES  ${EULER_WEB_ABS}
    )
endif()

# Проверка веб-слоя без Qt: резолв import-графа, наличие ассетов, отсутствие
# внешних URL, валидность woff2. Тот же скрипт вызывается из make js.
find_program(EULER_NODE_EXECUTABLE NAMES node nodejs)
if(EULER_NODE_EXECUTABLE)
    add_custom_target(check-web
        COMMAND "${EULER_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify-web.mjs"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Проверка веб-слоя (import-граф, ассеты, CSP)"
        VERBATIM
    )
else()
    message(WARNING "node не найден — цель check-web и JS-тесты недоступны")
endif()

# --------------------------------------------------------------------- тесты
if(EULER_BUILD_TESTS)
    enable_testing()
    add_executable(euler_tests
        tests/main.cpp
        tests/test_codec.cpp
        tests/test_document.cpp
        tests/test_features.cpp
        src/ink/codec.cpp
        src/ink/document.cpp
        src/ink/export.cpp
    )
    target_include_directories(euler_tests PRIVATE src)
    if(MSVC)
        target_compile_options(euler_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(euler_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME euler_tests COMMAND euler_tests)
    if(EULER_NODE_EXECUTABLE)
        add_test(NAME euler_web
            COMMAND "${EULER_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify-web.mjs")
        set_tests_properties(euler_web PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endif()

# ------------------------------------------------------------- установка
# Артефакты упаковки проверяются на конфигурации: упасть здесь дешевле, чем
# выпустить пакет без .desktop или иконки.
foreach(asset
    packaging/euler-whiteboard.desktop
    packaging/icons/hicolor/256x256/apps/euler-whiteboard.png
    README.md)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${asset}")
        message(FATAL_ERROR "нет файла упаковки: ${asset}")
    endif()
endforeach()

include(GNUInstallDirs)

install(TARGETS euler
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

# Веб-слой ставится всегда: при вшитом qrc это бесплатный fallback-режим
# (--web-root), при EULER_EMBED_WEB=OFF — единственный способ запуска.
install(DIRECTORY "${EULER_WEB_DIR}/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/euler-whiteboard/web"
    COMPONENT runtime
)

install(FILES packaging/euler-whiteboard.desktop
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    COMPONENT runtime
)

install(DIRECTORY packaging/icons/hicolor
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons"
    COMPONENT runtime
)

install(FILES README.md
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    COMPONENT runtime
)

# ------------------------------------------------------------------ упаковка
set(CPACK_PACKAGE_NAME           "euler-whiteboard")
set(CPACK_PACKAGE_VENDOR         "Euler")
set(CPACK_PACKAGE_CONTACT        "Euler <dev@euler.invalid>")
set(CPACK_PACKAGE_VERSION        "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Euler Whiteboard — доска с перьевым вводом на Qt6 + WebEngine")
set(CPACK_PACKAGE_EXECUTABLES    "euler;Euler Whiteboard")
set(CPACK_PACKAGE_ICON           "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/hicolor/256x256/apps/euler-whiteboard.png")
set(CPACK_STRIP_FILES            ON)
set(CPACK_OUTPUT_DIRECTORY       "${CMAKE_BINARY_DIR}/dist")

set(CPACK_GENERATOR "TGZ")
if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "TGZ;DEB")
    set(CPACK_DEBIAN_PACKAGE_NAME          "euler-whiteboard")
    set(CPACK_DEBIAN_PACKAGE_SECTION       "graphics")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS     ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libqt6webenginewidgets6 (>= 6.5), libqt6webenginecore6 (>= 6.5), libqt6webchannel6 (>= 6.5)")
    set(CPACK_DEBIAN_FILE_NAME             DEB-DEFAULT)
    find_program(EULER_DPKG_EXECUTABLE NAMES dpkg)
    if(EULER_DPKG_EXECUTABLE)
        execute_process(
            COMMAND "${EULER_DPKG_EXECUTABLE}" --print-architecture
            OUTPUT_VARIABLE EULER_DEB_ARCH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
    endif()
    if(NOT EULER_DEB_ARCH)
        set(EULER_DEB_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE  "${EULER_DEB_ARCH}")
endif()

set(CPACK_SOURCE_GENERATOR "")
include(CPack)
