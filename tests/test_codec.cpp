#include "mini_test.h"

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "ink/codec.h"
#include "ink/point.h"

using namespace euler::ink;

namespace {

std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> out(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
        out[i] = static_cast<std::byte>(static_cast<unsigned char>(text[i]));
    return out;
}

Point makePoint(std::uint16_t x, std::uint16_t y, std::uint16_t pressure,
                std::int8_t tiltX, std::int8_t tiltY) {
    Point p;
    p.x = x;
    p.y = y;
    p.pressure = pressure;
    p.tiltX = tiltX;
    p.tiltY = tiltY;
    return p;
}

} // namespace

TEST(base64_known_vectors) {
    CHECK_EQ(toBase64(bytesOf("")), std::string(""));
    CHECK_EQ(toBase64(bytesOf("f")), std::string("Zg=="));
    CHECK_EQ(toBase64(bytesOf("fo")), std::string("Zm8="));
    CHECK_EQ(toBase64(bytesOf("foo")), std::string("Zm9v"));
    CHECK_EQ(toBase64(bytesOf("foob")), std::string("Zm9vYg=="));
    CHECK_EQ(toBase64(bytesOf("fooba")), std::string("Zm9vYmE="));
    CHECK_EQ(toBase64(bytesOf("foobar")), std::string("Zm9vYmFy"));
}

TEST(base64_roundtrip_random) {
    std::mt19937 rng(2024);
    for (int trial = 0; trial < 50; ++trial) {
        const std::size_t size = static_cast<std::size_t>(rng() % 97);
        std::vector<std::byte> source(size);
        for (std::byte& b : source)
            b = static_cast<std::byte>(rng() & 0xFF);

        const auto decoded = fromBase64(toBase64(source));
        CHECK(decoded.has_value());
        if (!decoded) continue;
        CHECK_EQ(decoded->size(), source.size());
        CHECK(*decoded == source);
    }
}

TEST(base64_rejects_broken_input) {
    CHECK(!fromBase64("Zm9v!").has_value());
    CHECK(!fromBase64("Zg==Zg==").has_value());
    CHECK(!fromBase64("Z").has_value());   // неполная группа — 6 бит без байта
}

TEST(points_wire_layout_is_little_endian) {
    // Формат зафиксирован: x, y, pressure u16 LE, tiltX, tiltY i8 — 8 байт.
    const Point p = makePoint(0x1234, 0x5678, 0x0102, -1, 2);
    const std::string encoded = encodePointsBase64(std::span<const Point>(&p, 1));

    const auto raw = fromBase64(encoded);
    CHECK(raw.has_value());
    if (!raw) return;
    CHECK_EQ(raw->size(), std::size_t{8});
    CHECK_EQ(std::to_integer<unsigned>((*raw)[0]), 0x34u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[1]), 0x12u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[2]), 0x78u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[3]), 0x56u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[4]), 0x02u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[5]), 0x01u);
    CHECK_EQ(std::to_integer<unsigned>((*raw)[6]), 0xFFu);  // -1
    CHECK_EQ(std::to_integer<unsigned>((*raw)[7]), 0x02u);
}

TEST(points_roundtrip_preserves_pressure_and_tilt) {
    std::vector<Point> source;
    source.push_back(makePoint(0, 0, 1024, 0, 0));
    source.push_back(makePoint(kPageWidth - 1, kPageHeight - 1, 731, -45, 60));
    source.push_back(makePoint(17, 900, 0, 90, -90));

    const auto restored = decodePointsBase64(encodePointsBase64(source));
    CHECK(restored.has_value());
    if (!restored) return;
    CHECK_EQ(restored->size(), source.size());

    for (std::size_t i = 0; i < source.size(); ++i) {
        CHECK_EQ((*restored)[i].x, source[i].x);
        CHECK_EQ((*restored)[i].y, source[i].y);
        CHECK_EQ((*restored)[i].pressure, source[i].pressure);
        CHECK_EQ((*restored)[i].tiltX, source[i].tiltX);
        CHECK_EQ((*restored)[i].tiltY, source[i].tiltY);
    }
}

TEST(points_decode_rejects_invalid_payload) {
    CHECK(!decodePointsBase64("").has_value());
    CHECK(!decodePointsBase64(toBase64(bytesOf("abcd"))).has_value());
    CHECK(!decodePointsBase64("***").has_value());

    std::vector<Point> many(4, makePoint(1, 1, 1, 0, 0));
    CHECK(!decodePointsBase64(encodePointsBase64(many), 3).has_value());
    CHECK(decodePointsBase64(encodePointsBase64(many), 4).has_value());
}

TEST(golden_vector_matches_js_client) {
    // Тот же массив точек и та же строка продублированы в tools/codec.test.mjs.
    // Расхождение здесь означает, что веб-клиент и C++ разошлись по формату.
    const std::array<Point, 4> golden = {{
        Point{0, 0, 0, 0, 0},
        Point{2099, 2969, 1024, -90, 90},
        Point{1234, 567, 512, -1, 1},
        Point{65535, 65535, 1023, -128, 127},
    }};
    constexpr std::string_view expected = "AAAAAAAAAAAzCJkLAASmWtIENwIAAv8B//////8DgH8=";

    CHECK_EQ(encodePointsBase64(golden), std::string(expected));

    const auto decoded = decodePointsBase64(expected);
    CHECK(decoded.has_value());
    if (!decoded) return;
    CHECK_EQ(decoded->size(), golden.size());
    for (std::size_t i = 0; i < golden.size(); ++i) {
        CHECK_EQ((*decoded)[i].x, golden[i].x);
        CHECK_EQ((*decoded)[i].y, golden[i].y);
        CHECK_EQ((*decoded)[i].pressure, golden[i].pressure);
        CHECK_EQ((*decoded)[i].tiltX, golden[i].tiltX);
        CHECK_EQ((*decoded)[i].tiltY, golden[i].tiltY);
    }
}
