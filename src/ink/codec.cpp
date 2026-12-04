#include "ink/codec.h"

#include <array>
#include <cstdint>

namespace euler::ink {
namespace {

constexpr std::string_view kAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

constexpr std::array<std::int16_t, 256> makeReverseTable() {
    std::array<std::int16_t, 256> table{};
    table.fill(-1);
    for (std::size_t i = 0; i < kAlphabet.size(); ++i)
        table[static_cast<unsigned char>(kAlphabet[i])] = static_cast<std::int16_t>(i);
    return table;
}

constexpr std::array<std::int16_t, 256> kReverse = makeReverseTable();

void appendLittleEndian(std::vector<std::byte>& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFu));
}

} // namespace

std::string toBase64(std::span<const std::byte> bytes) {
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);

    std::size_t i = 0;
    for (; i + 2 < bytes.size(); i += 3) {
        const std::uint32_t chunk = (std::uint32_t(std::to_integer<unsigned>(bytes[i])) << 16)
                                  | (std::uint32_t(std::to_integer<unsigned>(bytes[i + 1])) << 8)
                                  |  std::uint32_t(std::to_integer<unsigned>(bytes[i + 2]));
        out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
        out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
        out.push_back(kAlphabet[(chunk >> 6) & 0x3F]);
        out.push_back(kAlphabet[chunk & 0x3F]);
    }

    const std::size_t tail = bytes.size() - i;
    if (tail == 1) {
        const std::uint32_t chunk = std::uint32_t(std::to_integer<unsigned>(bytes[i])) << 16;
        out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
        out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
        out.push_back('=');
        out.push_back('=');
    } else if (tail == 2) {
        const std::uint32_t chunk = (std::uint32_t(std::to_integer<unsigned>(bytes[i])) << 16)
                                  | (std::uint32_t(std::to_integer<unsigned>(bytes[i + 1])) << 8);
        out.push_back(kAlphabet[(chunk >> 18) & 0x3F]);
        out.push_back(kAlphabet[(chunk >> 12) & 0x3F]);
        out.push_back(kAlphabet[(chunk >> 6) & 0x3F]);
        out.push_back('=');
    }
    return out;
}

std::optional<std::vector<std::byte>> fromBase64(std::string_view text) {
    std::vector<std::byte> out;
    out.reserve((text.size() / 4) * 3);

    std::uint32_t buffer = 0;
    int bits = 0;
    bool seenPadding = false;

    for (const char ch : text) {
        if (ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t')
            continue;
        if (ch == '=') {
            seenPadding = true;
            continue;
        }
        if (seenPadding)
            return std::nullopt;  // данные после '=' — повреждённая строка

        const std::int16_t value = kReverse[static_cast<unsigned char>(ch)];
        if (value < 0)
            return std::nullopt;

        buffer = (buffer << 6) | std::uint32_t(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::byte>((buffer >> bits) & 0xFFu));
        }
    }

    // Остаток ровно в один base64-символ (6 бит) — это уже не байт и признак
    // обрезанной строки; 2 или 4 лишних бита допустимы (unpadded base64).
    if (bits >= 6)
        return std::nullopt;

    return out;
}

std::string encodePointsBase64(std::span<const Point> points) {
    std::vector<std::byte> raw;
    raw.reserve(points.size() * sizeof(Point));

    for (const Point& p : points) {
        appendLittleEndian(raw, p.x, 2);
        appendLittleEndian(raw, p.y, 2);
        appendLittleEndian(raw, p.pressure, 2);
        raw.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(p.tiltX)));
        raw.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(p.tiltY)));
    }
    return toBase64(raw);
}

std::optional<std::vector<Point>> decodePointsBase64(std::string_view text, std::size_t maxPoints) {
    auto raw = fromBase64(text);
    if (!raw)
        return std::nullopt;
    if (raw->size() % sizeof(Point) != 0)
        return std::nullopt;

    const std::size_t count = raw->size() / sizeof(Point);
    if (count < kMinPointsPerStroke || count > maxPoints)
        return std::nullopt;

    const auto byteAt = [&raw](std::size_t index) {
        return std::to_integer<std::uint16_t>((*raw)[index]);
    };
    const auto readU16 = [&byteAt](std::size_t index) {
        return static_cast<std::uint16_t>(byteAt(index) | (byteAt(index + 1) << 8));
    };

    std::vector<Point> points;
    points.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t base = i * sizeof(Point);
        Point p;
        p.x = readU16(base + 0);
        p.y = readU16(base + 2);
        p.pressure = readU16(base + 4);
        p.tiltX = static_cast<std::int8_t>(byteAt(base + 6) & 0xFF);
        p.tiltY = static_cast<std::int8_t>(byteAt(base + 7) & 0xFF);
        points.push_back(p);
    }
    return points;
}

} // namespace euler::ink
