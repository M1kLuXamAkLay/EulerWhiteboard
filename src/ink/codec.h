// Кодек точек: std::vector<Point> <-> base64(little-endian 8 байт/точка).
// Реализация без зависимостей (ни Qt, ни boost) — чтобы ядро тестировалось
// обычным компилятором.
#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ink/point.h"

namespace euler::ink {

std::string toBase64(std::span<const std::byte> bytes);
std::optional<std::vector<std::byte>> fromBase64(std::string_view text);

std::string encodePointsBase64(std::span<const Point> points);

// Возвращает std::nullopt, если текст не base64, размер не кратен 8,
// либо число точек выходит за [kMinPointsPerStroke, maxPoints].
std::optional<std::vector<Point>> decodePointsBase64(std::string_view text,
                                                     std::size_t maxPoints = kMaxPointsPerStroke);

} // namespace euler::ink
