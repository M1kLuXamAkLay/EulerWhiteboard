# Сборка и проверки ядра чернил. Без внешних зависимостей: ни Qt, ни boost.
#   make          — всё: C++ тесты, JS-кодек, статическая проверка веб-слоя
#   make test     — C++ тесты
#   make js       — JS-кодек + веб-слой
#   make web      — только проверка веб-слоя (import-граф, ассеты, CSP)
#   make asan     — прогон под ASan/UBSan
#   make lint     — shellcheck для scripts/*.sh
#   make icons    — перегенерировать иконки из scripts/make-icons.py
#   make clean
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
INCLUDES  = -Isrc
SRC       = src/ink/codec.cpp src/ink/document.cpp src/ink/export.cpp
TEST_SRC  = tests/main.cpp tests/test_codec.cpp tests/test_document.cpp tests/test_features.cpp
BUILD     = build

.PHONY: all test js web asan lint cmake-lint icons clean

all: test js

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/tests: $(SRC) $(TEST_SRC) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SRC) $(TEST_SRC) -o $@

test: $(BUILD)/tests
	./$(BUILD)/tests

js: codec web

codec:
	node tools/codec.test.mjs

web:
	node tools/verify-web.mjs

asan: | $(BUILD)
	$(CXX) -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INCLUDES) $(SRC) $(TEST_SRC) -o $(BUILD)/tests_asan
	./$(BUILD)/tests_asan

lint:
	shellcheck -S warning scripts/*.sh

# Конфигурация CMakeLists.txt на заглушке Qt (tests/cmake-stub): проверяет, что
# весь web/ попал в qrc, что install- и CPack-правила конфигурируются без Qt.
cmake-lint: | $(BUILD)
	cmake -S . -B $(BUILD)/cmake-lint \
		-DCMAKE_PREFIX_PATH="$(CURDIR)/tests/cmake-stub" \
		-DEULER_BUILD_TESTS=ON -DCMAKE_AUTOMOC=OFF >/dev/null
	grep -qx 'js/page-ink.js' $(BUILD)/cmake-lint/qrc-files.txt
	grep -qx 'js/tools.js'    $(BUILD)/cmake-lint/qrc-files.txt
	grep -qx 'js/codec.js'    $(BUILD)/cmake-lint/qrc-files.txt
	test -f $(BUILD)/cmake-lint/CPackConfig.cmake
	test -f $(BUILD)/cmake-lint/cmake_install.cmake
	@echo "cmake-lint: ok"

icons:
	python3 scripts/make-icons.py

clean:
	rm -rf $(BUILD)
