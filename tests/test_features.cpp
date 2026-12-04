// Тесты новых возможностей ядра: экспорт SVG, выделение/трансформация, слои.
#include "mini_test.h"

#include <string>
#include <vector>

#include "ink/document.h"
#include "ink/export.h"

using namespace euler::ink;

namespace {

Stroke makeStroke(std::uint16_t y, std::size_t points = 3, std::uint32_t argb = 0xFF2E1C20u) {
    Stroke stroke;
    stroke.width = 30;
    stroke.argb = argb;
    for (std::size_t i = 0; i < points; ++i) {
        Point p;
        p.x = static_cast<std::uint16_t>(100 + i * 7);
        p.y = y;
        p.pressure = 512;
        stroke.points.push_back(p);
    }
    return stroke;
}

Bounds rect(std::uint16_t x0, std::uint16_t y0, std::uint16_t x1, std::uint16_t y1) {
    Bounds b;
    b.minX = x0; b.minY = y0; b.maxX = x1; b.maxY = y1; b.valid = true;
    return b;
}

std::vector<Point> lassoY(std::uint16_t y, std::uint16_t fromX, std::uint16_t toX) {
    std::vector<Point> path;
    for (std::uint16_t x = fromX; x <= toX; x += 5) {
        Point p; p.x = x; p.y = y; path.push_back(p);
    }
    return path;
}

} // namespace

// ---------------------------------------------------------------- экспорт

TEST(export_empty_page_has_svg_shell) {
    Page page;
    const std::string svg = exportSvg(page);
    CHECK(svg.find("<svg") != std::string::npos);
    CHECK(svg.find("2100 2970") != std::string::npos);
    CHECK(svg.find("</svg>") != std::string::npos);
    CHECK(svg.find("<path") == std::string::npos);
}

TEST(export_stroke_has_color_and_width) {
    Page page;
    CHECK(!page.add(makeStroke(100, 3, 0xFF8F4C56u)).has_value());
    const std::string svg = exportSvg(page);
    CHECK(svg.find("#8f4c56") != std::string::npos);
    CHECK(svg.find("stroke-width=\"3.00\"") != std::string::npos);
    CHECK(svg.find("M100,100") != std::string::npos);
}

TEST(export_respects_layer_visibility) {
    Page page;
    CHECK(page.addLayer("фон"));
    page.setActiveLayer(1);
    CHECK(!page.add(makeStroke(500)).has_value());
    page.setActiveLayer(0);
    CHECK(!page.add(makeStroke(100)).has_value());

    page.setLayerVisible(1, false);
    const std::string svg = exportSvg(page);
    CHECK(svg.find("M100,100") != std::string::npos);   // слой 0 виден
    CHECK(svg.find("M100,500") == std::string::npos);   // слой 1 скрыт
}

// ------------------------------------------------------------- выделение

TEST(select_by_rect) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(400)).has_value());

    CHECK_EQ(page.selectByRect(rect(0, 0, 300, 150)), std::size_t{1});
    CHECK_EQ(page.selection().size(), std::size_t{1});
    CHECK_EQ(page.selection()[0], std::size_t{0});
}

TEST(select_by_lasso) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(400)).has_value());

    CHECK_EQ(page.selectByLasso(lassoY(100, 90, 130), 5), std::size_t{1});
    CHECK_EQ(page.selection().size(), std::size_t{1});
}

TEST(move_selection_is_undoable) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(400)).has_value());

    CHECK_EQ(page.selectByRect(rect(0, 0, 300, 150)), std::size_t{1});
    CHECK(page.moveSelection(50, 25));
    CHECK_EQ(page.strokes()[0].points[0].x, std::uint16_t{150});
    CHECK_EQ(page.strokes()[0].points[0].y, std::uint16_t{125});

    CHECK(page.undo());
    CHECK_EQ(page.strokes()[0].points[0].x, std::uint16_t{100});
    CHECK_EQ(page.strokes()[0].points[0].y, std::uint16_t{100});

    CHECK(page.redo());
    CHECK_EQ(page.strokes()[0].points[0].x, std::uint16_t{150});
}

TEST(move_selection_clamps_to_page) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK_EQ(page.selectByRect(rect(0, 0, 300, 150)), std::size_t{1});
    CHECK(page.moveSelection(-10000, -10000));
    CHECK_EQ(page.strokes()[0].points[0].x, std::uint16_t{0});
    CHECK_EQ(page.strokes()[0].points[0].y, std::uint16_t{0});
}

TEST(delete_selection_is_undoable) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(200)).has_value());
    CHECK(!page.add(makeStroke(300)).has_value());

    CHECK_EQ(page.selectByRect(rect(0, 150, 500, 250)), std::size_t{1});
    CHECK_EQ(page.deleteSelection(), std::size_t{1});
    CHECK_EQ(page.strokes().size(), std::size_t{2});
    CHECK_EQ(page.pointCount(), std::size_t{6});

    CHECK(page.undo());
    CHECK_EQ(page.strokes().size(), std::size_t{3});
    CHECK_EQ(page.strokes()[1].points[0].y, std::uint16_t{200});

    CHECK(page.redo());
    CHECK_EQ(page.strokes().size(), std::size_t{2});
}

// ------------------------------------------------------------------- слои

TEST(layers_add_draw_visibility) {
    Page page;
    CHECK_EQ(page.layerCount(), std::size_t{1});
    CHECK_EQ(page.layerName(0), std::string("Слой 1"));

    CHECK(page.addLayer("фон"));
    CHECK_EQ(page.layerCount(), std::size_t{2});
    CHECK_EQ(page.activeLayer(), std::size_t{1});

    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK_EQ(page.strokes()[0].layer, std::uint16_t{1});
    CHECK_EQ(page.visibleStrokes().size(), std::size_t{1});

    page.setLayerVisible(1, false);
    CHECK_EQ(page.visibleStrokes().size(), std::size_t{0});
    page.setLayerVisible(1, true);
    CHECK_EQ(page.visibleStrokes().size(), std::size_t{1});
}

TEST(layer_lock_rejects_add) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(page.setLayerLocked(0, true));
    CHECK(page.add(makeStroke(200)).has_value());
    CHECK_EQ(page.strokes().size(), std::size_t{1});
    CHECK(page.setLayerLocked(0, false));
    CHECK(!page.add(makeStroke(300)).has_value());
    CHECK_EQ(page.strokes().size(), std::size_t{2});
}

TEST(layer_remove_only_empty) {
    Page page;
    CHECK(page.addLayer("второй"));
    page.setActiveLayer(0);
    CHECK(!page.add(makeStroke(100)).has_value());

    CHECK(!page.removeLayer(0));   // слой 0 не пуст
    CHECK(page.removeLayer(1));    // слой 1 пуст
    CHECK_EQ(page.layerCount(), std::size_t{1});
}

TEST(restore_preserves_layer_and_skips_history) {
    Page page;
    CHECK(page.addLayer("слой2"));
    page.setActiveLayer(1);
    Stroke s = makeStroke(100);
    s.layer = 0;   // вручную задаём слой 0
    CHECK(!page.restore(std::move(s)).has_value());
    CHECK_EQ(page.strokes()[0].layer, std::uint16_t{0});
    CHECK(!page.canUndo());   // restore не пишет в историю
}

TEST(layer_rename) {
    Page page;
    CHECK(page.renameLayer(0, "черновик"));
    CHECK_EQ(page.layerName(0), std::string("черновик"));
    CHECK(!page.renameLayer(9, "нет"));
}
