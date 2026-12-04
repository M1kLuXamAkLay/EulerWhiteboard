// Экспорт страницы в SVG. Qt-free: тестируется обычным компилятором.
#pragma once

#include <string>

#include "ink/document.h"

namespace euler::ink {

// Экспортирует страницу в SVG. viewBox 2100x2970 (A4 в 0.1 мм), размеры 210x297 мм.
// Выводятся только видимые слои, штрихи в порядке отрисовки.
std::string exportSvg(const Page& page);

} // namespace euler::ink
