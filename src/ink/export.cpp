#include "ink/export.h"

#include <cstdio>

namespace euler::ink {
namespace {

std::string hexColor(std::uint32_t argb) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x",
                  (argb >> 16) & 0xFFu, (argb >> 8) & 0xFFu, argb & 0xFFu);
    return std::string(buf);
}

double alphaOf(std::uint32_t argb) {
    return static_cast<double>((argb >> 24) & 0xFFu) / 255.0;
}

void appendStroke(std::string& out, const Stroke& stroke) {
    if (stroke.points.empty())
        return;
    char buf[64];
    out += "<path d=\"";
    for (std::size_t i = 0; i < stroke.points.size(); ++i) {
        const Point& p = stroke.points[i];
        std::snprintf(buf, sizeof(buf), "%c%d,%d", i == 0 ? 'M' : 'L',
                      static_cast<int>(p.x), static_cast<int>(p.y));
        out += buf;
    }
    out += "\" fill=\"none\" stroke=\"";
    out += hexColor(stroke.argb);
    out += "\" stroke-width=\"";
    std::snprintf(buf, sizeof(buf), "%.2f", stroke.width / 10.0); // 0.1 мм -> мм
    out += buf;
    out += "\" stroke-linecap=\"round\" stroke-linejoin=\"round\"";
    const double a = alphaOf(stroke.argb);
    if (a < 1.0) {
        out += " opacity=\"";
        std::snprintf(buf, sizeof(buf), "%.3f", a);
        out += buf;
        out += "\"";
    }
    out += "/>\n";
}

} // namespace

std::string exportSvg(const Page& page) {
    std::string out;
    out.reserve(256 + page.strokes().size() * 96);
    out += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"210mm\" height=\"297mm\" "
           "viewBox=\"0 0 2100 2970\">\n";
    for (const Stroke& stroke : page.visibleStrokes())
        appendStroke(out, stroke);
    out += "</svg>\n";
    return out;
}

} // namespace euler::ink
