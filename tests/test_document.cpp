#include "mini_test.h"

#include <random>
#include <vector>

#include "ink/document.h"

using namespace euler::ink;

namespace {

Stroke makeStroke(std::uint16_t y, std::size_t points = 3, std::uint16_t width = 30) {
    Stroke stroke;
    stroke.width = width;
    stroke.argb = 0xFF2E1C20u;
    stroke.points.reserve(points);
    for (std::size_t i = 0; i < points; ++i) {
        Point p;
        p.x = static_cast<std::uint16_t>(100 + i * 7);
        p.y = y;
        p.pressure = 512;
        stroke.points.push_back(p);
    }
    return stroke;
}

std::vector<Point> makePath(std::uint16_t y, std::uint16_t fromX, std::uint16_t toX) {
    std::vector<Point> path;
    for (std::uint16_t x = fromX; x <= toX; x += 5) {
        Point p;
        p.x = x;
        p.y = y;
        path.push_back(p);
    }
    return path;
}

bool sameStrokes(const std::vector<Stroke>& a, const std::vector<Stroke>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].points.size() != b[i].points.size()) return false;
        if (a[i].argb != b[i].argb) return false;
        if (a[i].width != b[i].width) return false;
        if (a[i].tool != b[i].tool) return false;
        for (std::size_t k = 0; k < a[i].points.size(); ++k) {
            const Point& p = a[i].points[k];
            const Point& q = b[i].points[k];
            if (p.x != q.x || p.y != q.y || p.pressure != q.pressure ||
                p.tiltX != q.tiltX || p.tiltY != q.tiltY)
                return false;
        }
    }
    return true;
}

} // namespace

TEST(add_and_undo_redo_single_stroke) {
    Page page;
    CHECK_EQ(page.pointCount(), std::size_t{0});
    CHECK(!page.canUndo());
    CHECK(!page.canRedo());

    CHECK(!page.add(makeStroke(300)).has_value());
    CHECK_EQ(page.strokes().size(), std::size_t{1});
    CHECK_EQ(page.pointCount(), std::size_t{3});
    CHECK(page.canUndo());

    CHECK(page.undo());
    CHECK_EQ(page.strokes().size(), std::size_t{0});
    CHECK_EQ(page.pointCount(), std::size_t{0});
    CHECK(page.canRedo());

    CHECK(page.redo());
    CHECK_EQ(page.strokes().size(), std::size_t{1});
    CHECK_EQ(page.pointCount(), std::size_t{3});
}

TEST(undo_drops_redo_branch) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(200)).has_value());
    CHECK(page.undo());
    CHECK(page.canRedo());

    CHECK(!page.add(makeStroke(300)).has_value());
    CHECK(!page.canRedo());          // новая операция обнуляет redo
    CHECK_EQ(page.strokes().size(), std::size_t{2});
    CHECK_EQ(page.strokes()[1].points[0].y, std::uint16_t{300});
}

TEST(rejects_points_outside_page) {
    Page page;
    Stroke stroke = makeStroke(100);
    stroke.points[1].x = kPageWidth;      // ровно за границей
    const auto error = page.add(std::move(stroke));
    CHECK(error.has_value());
    CHECK_EQ(page.strokes().size(), std::size_t{0});
    CHECK_EQ(page.pointCount(), std::size_t{0});
    CHECK(!page.canUndo());               // неудачный add не попадает в историю
}

TEST(rejects_out_of_range_width_and_oversized_stroke) {
    Page page;
    Stroke narrow = makeStroke(100);
    narrow.width = kMinWidth - 1;
    CHECK(page.add(std::move(narrow)).has_value());

    Stroke wide = makeStroke(100);
    wide.width = kMaxWidth + 1;
    CHECK(page.add(std::move(wide)).has_value());

    Stroke huge = makeStroke(100, kMaxPointsPerStroke + 1);
    CHECK(page.add(std::move(huge)).has_value());
}

TEST(clamps_pressure_to_max) {
    Page page;
    Stroke stroke = makeStroke(100);
    stroke.points[0].pressure = 9999;
    stroke.points[1].pressure = 0;
    CHECK(!page.add(std::move(stroke)).has_value());

    const auto& stored = page.strokes().at(0);
    CHECK_EQ(stored.points[0].pressure, kMaxPressure);
    CHECK_EQ(stored.points[1].pressure, std::uint16_t{0});
}

TEST(erase_hits_only_within_radius) {
    Page far;
    CHECK(!far.add(makeStroke(300)).has_value());
    const auto pathFar = makePath(400, 100, 140);
    CHECK_EQ(far.erase(pathFar, 10), std::size_t{0});
    CHECK_EQ(far.strokes().size(), std::size_t{1});

    Page reached;
    CHECK(!reached.add(makeStroke(300)).has_value());
    CHECK_EQ(reached.erase(pathFar, 60), std::size_t{0});   // 400-300=100 > 60+15

    Page close;
    CHECK(!close.add(makeStroke(300)).has_value());
    const auto pathNear = makePath(340, 100, 140);          // 40 единиц ниже
    CHECK_EQ(close.erase(pathNear, 60), std::size_t{1});    // 40 <= 60+15
    CHECK_EQ(close.strokes().size(), std::size_t{0});
    CHECK_EQ(close.pointCount(), std::size_t{0});
}

TEST(erase_is_undoable_and_redoable) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(200)).has_value());
    CHECK(!page.add(makeStroke(300)).has_value());

    const auto path = makePath(200, 0, 200);
    CHECK_EQ(page.erase(path, 20), std::size_t{1});     // только средний штрих
    CHECK_EQ(page.strokes().size(), std::size_t{2});
    CHECK_EQ(page.pointCount(), std::size_t{6});

    CHECK(page.undo());
    CHECK_EQ(page.strokes().size(), std::size_t{3});
    CHECK_EQ(page.pointCount(), std::size_t{9});
    CHECK_EQ(page.strokes()[1].points[0].y, std::uint16_t{200});  // вернулся на место

    CHECK(page.redo());
    CHECK_EQ(page.strokes().size(), std::size_t{2});
    CHECK_EQ(page.pointCount(), std::size_t{6});
}

TEST(erase_empty_page_is_noop_for_history) {
    Page page;
    const auto path = makePath(100, 0, 50);
    CHECK_EQ(page.erase(path, 30), std::size_t{0});
    CHECK(!page.canUndo());
}

TEST(undo_all_then_redo_all_restores_state) {
    std::mt19937 rng(4242);
    Page page;

    for (int step = 0; step < 80; ++step) {
        const unsigned roll = rng() % 4;
        if (roll == 0) {
            const std::uint16_t y = static_cast<std::uint16_t>(50 + rng() % 2800);
            const std::size_t points = 1 + rng() % 40;
            (void)page.add(makeStroke(y, points));
        } else if (roll == 1) {
            const std::uint16_t y = static_cast<std::uint16_t>(50 + rng() % 2800);
            const std::uint16_t from = static_cast<std::uint16_t>(rng() % 1800);
            const auto path = makePath(y, from, static_cast<std::uint16_t>(from + 200));
            (void)page.erase(path, static_cast<std::uint16_t>(5 + rng() % 40));
        } else if (roll == 2) {
            (void)page.undo();
        } else {
            (void)page.redo();
        }
    }

    // Снимок делаем в «голове» истории: если в redo что-то осталось,
    // сначала доигрываем до конца, иначе redo-all законно уйдёт на шаг вперёд.
    while (page.canRedo())
        CHECK(page.redo());
    CHECK(!page.canRedo());

    const std::vector<Stroke> snapshot = page.strokes();
    const std::size_t snapshotPoints = page.pointCount();

    std::size_t undoSteps = 0;
    while (page.canUndo()) {
        CHECK(page.undo());
        ++undoSteps;
    }
    CHECK_EQ(page.strokes().size(), std::size_t{0});
    CHECK_EQ(page.pointCount(), std::size_t{0});
    CHECK(snapshotPoints > 0);
    CHECK(undoSteps > 0);

    std::size_t redoSteps = 0;
    while (page.canRedo()) {
        CHECK(page.redo());
        ++redoSteps;
    }
    CHECK_EQ(redoSteps, undoSteps);
    CHECK(sameStrokes(page.strokes(), snapshot));
    CHECK_EQ(page.pointCount(), snapshotPoints);
}

TEST(redo_all_lands_on_history_head_even_after_partial_undo) {
    Page page;
    CHECK(!page.add(makeStroke(100)).has_value());
    CHECK(!page.add(makeStroke(200)).has_value());
    CHECK(!page.add(makeStroke(300)).has_value());
    const std::vector<Stroke> head = page.strokes();

    while (page.canRedo()) page.redo();
    CHECK(page.undo());
    CHECK(page.undo());
    CHECK(page.canRedo());
    while (page.canRedo()) CHECK(page.redo());
    CHECK(sameStrokes(page.strokes(), head));

    while (page.canUndo()) CHECK(page.undo());
    while (page.canRedo()) CHECK(page.redo());
    CHECK(sameStrokes(page.strokes(), head));
    CHECK_EQ(page.pointCount(), std::size_t{9});
    CHECK(!page.canRedo());
}

TEST(document_pages_are_independent) {
    Document doc;
    CHECK_EQ(doc.pageCount(), std::size_t{1});
    CHECK(doc.addPage());
    CHECK_EQ(doc.pageCount(), std::size_t{2});

    CHECK(!doc.page(0)->add(makeStroke(100)).has_value());
    CHECK_EQ(doc.page(0)->strokes().size(), std::size_t{1});
    CHECK_EQ(doc.page(1)->strokes().size(), std::size_t{0});

    CHECK(doc.page(0)->undo());
    CHECK_EQ(doc.page(0)->strokes().size(), std::size_t{0});
    CHECK(!doc.page(1)->canUndo());       // история не перетекает между страницами

    CHECK(doc.page(7) == nullptr);
    CHECK(doc.removeLastPage());
    CHECK(!doc.removeLastPage());         // последнюю страницу удалить нельзя
    CHECK_EQ(doc.pageCount(), std::size_t{1});
}

TEST(document_remove_page_keeps_at_least_one) {
    Document doc;
    CHECK(doc.addPage());
    CHECK(doc.addPage());
    CHECK_EQ(doc.pageCount(), std::size_t{3});

    CHECK(!doc.removePage(9));            // индекса нет
    CHECK(doc.removePage(1));
    CHECK_EQ(doc.pageCount(), std::size_t{2});
    CHECK(doc.removePage(0));
    CHECK_EQ(doc.pageCount(), std::size_t{1});
    CHECK(!doc.removePage(0));            // последнюю нельзя
}
