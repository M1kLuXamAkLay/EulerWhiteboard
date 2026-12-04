# ЗАГЛУШКА Qt6 для офлайн-проверки CMakeLists.txt (цель `make cmake-lint`).
#
# Здесь нет ни Qt, ни линковки: цели — INTERFACE IMPORTED, функции qt_* пустые.
# Смысл — прогнать конфигурацию проекта целиком на машине без Qt и поймать
# ошибки в install()/CPack/составе qrc. Для реальной сборки этот каталог
# не используется никогда: он лежит только в CMAKE_PREFIX_PATH цели линта.

set(Qt6_FOUND TRUE)
set(Qt6_VERSION 6.9.0)
set(Qt6_VERSION_MAJOR 6)
set(Qt6_VERSION_MINOR 9)
set(Qt6_VERSION_PATCH 0)

foreach(component Core Gui Widgets WebEngineWidgets WebChannel)
    set(Qt6_${component}_FOUND TRUE)
    set(Qt6${component}_VERSION "${Qt6_VERSION}")
    set(Qt6${component}_VERSION_MAJOR 6)
    set(Qt6${component}_VERSION_MINOR 9)
    if(NOT TARGET Qt6::${component})
        add_library(Qt6::${component} INTERFACE IMPORTED)
    endif()
endforeach()

# AUTOMOC ищет Qt6::moc; для линта достаточно заглушки (код не компилируется).
if(NOT TARGET Qt6::moc)
    add_executable(Qt6::moc IMPORTED)
    set_target_properties(Qt6::moc PROPERTIES IMPORTED_LOCATION "/bin/true")
endif()

function(qt_standard_project_setup)
endfunction()

function(qt_add_executable target)
    add_executable(${target} EXCLUDE_FROM_ALL ${ARGN})
endfunction()

# Повторяет разбор аргументов qt_add_resources и складывает список файлов в
# qrc-files.txt: линт проверяет, что в qrc попал весь web/ (page-ink.js и
# tools.js когда-то выпадали из рукописного списка).
function(qt_add_resources target name)
    cmake_parse_arguments(RES "" "PREFIX;BASE" "FILES" ${ARGN})
    if(NOT RES_PREFIX OR NOT RES_BASE OR NOT RES_FILES)
        message(FATAL_ERROR "qt_add_resources: ожидались PREFIX, BASE и FILES")
    endif()
    set(manifest "${CMAKE_BINARY_DIR}/qrc-files.txt")
    file(WRITE "${manifest}" "")
    foreach(file IN LISTS RES_FILES)
        file(RELATIVE_PATH rel "${RES_BASE}" "${file}")
        file(APPEND "${manifest}" "${rel}\n")
    endforeach()
    message(STATUS "stub: ${target}/${name} → ${RES_FILES}")
endfunction()
