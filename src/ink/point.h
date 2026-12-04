// Единица хранения чернил. Формат на проводе (JS <-> C++) — ровно 8 байт на точку,
// little-endian, порядок полей фиксирован. Совпадает с web/js/codec.js:
//   [0..1] x u16 | [2..3] y u16 | [4..5] pressure u16 | [6] tiltX i8 | [7] tiltY i8
#pragma once

#include <cstddef>
#include <cstdint>

namespace euler::ink {

// A4 в единицах 0.1 мм: 210 x 297 мм. Верхний левый угол страницы — (0, 0).
inline constexpr std::uint16_t kPageWidth = 2100;
inline constexpr std::uint16_t kPageHeight = 2970;

inline constexpr std::uint16_t kMaxPressure = 1024;

// Лимиты одного штриха — общие для модели, кодека и валидации моста.
inline constexpr std::size_t kMinPointsPerStroke = 1;
inline constexpr std::size_t kMaxPointsPerStroke = 20'000;

struct Point {
    std::uint16_t x = 0;                   // 0.1 мм, [0, kPageWidth)
    std::uint16_t y = 0;                   // 0.1 мм, [0, kPageHeight)
    std::uint16_t pressure = kMaxPressure; // 0..kMaxPressure; kMaxPressure == "нет данных"
    std::int8_t tiltX = 0;                 // градусы, -90..90; 0 == "нет данных"
    std::int8_t tiltY = 0;
};

static_assert(sizeof(Point) == 8, "формат точки на проводе зафиксирован: 8 байт");
static_assert(offsetof(Point, tiltX) == 6, "tiltX обязан лежать по смещению 6");
static_assert(alignof(Point) <= 8, "Point не должен требовать экзотического выравнивания");

} // namespace euler::ink
