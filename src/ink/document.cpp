#include "ink/document.h"

#include <algorithm>
#include <cmath>

namespace euler::ink {
namespace {

// Квадрат расстояния от точки до отрезка. double — чтобы не накапливать
// ошибку при больших координатах страницы.
double distanceSqToSegment(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax;
    const double dy = by - ay;
    const double lenSq = dx * dx + dy * dy;
    if (lenSq <= 0.0) {
        const double ex = px - ax;
        const double ey = py - ay;
        return ex * ex + ey * ey;
    }
    double t = ((px - ax) * dx + (py - ay) * dy) / lenSq;
    t = std::clamp(t, 0.0, 1.0);
    const double cx = ax + t * dx;
    const double cy = ay + t * dy;
    const double ex = px - cx;
    const double ey = py - cy;
    return ex * ex + ey * ey;
}

bool strokeTouchesPath(const Stroke& stroke, std::span<const Point> path, double reach) {
    const double reachSq = reach * reach;
    const auto& pts = stroke.points;
    if (pts.empty()) return false;

    if (pts.size() == 1) {
        for (const Point& q : path) {
            if (distanceSqToSegment(q.x, q.y, pts[0].x, pts[0].y, pts[0].x, pts[0].y) <= reachSq)
                return true;
        }
        return false;
    }

    for (std::size_t i = 1; i < pts.size(); ++i) {
        const Point& a = pts[i - 1];
        const Point& b = pts[i];
        for (const Point& q : path) {
            if (distanceSqToSegment(q.x, q.y, a.x, a.y, b.x, b.y) <= reachSq)
                return true;
        }
    }
    return false;
}

} // namespace

std::optional<std::string> Page::add(Stroke stroke) {
    const std::size_t count = stroke.points.size();
    if (count < kMinPointsPerStroke)
        return std::string("штрих без точек");
    if (count > kMaxPointsPerStroke)
        return std::string("слишком много точек в штрихе");
    if (m_strokes.size() >= kMaxStrokesPerPage)
        return std::string("страница переполнена штрихами");
    if (m_pointCount + count > kMaxPointsPerPage)
        return std::string("страница переполнена точками");
    if (stroke.width < kMinWidth || stroke.width > kMaxWidth)
        return std::string("толщина вне допустимого диапазона");
    if (m_activeLayer >= m_layers.size() || m_layers[m_activeLayer].locked)
        return std::string("активный слой заблокирован");
    stroke.layer = static_cast<std::uint16_t>(m_activeLayer);

    Bounds bounds;
    for (Point& p : stroke.points) {
        if (p.x >= kPageWidth || p.y >= kPageHeight)
            return std::string("точка за пределами страницы");
        if (p.pressure > kMaxPressure)
            p.pressure = kMaxPressure;
        bounds.extend(p);
    }
    stroke.bounds = bounds;

    m_pointCount += count;
    const std::size_t index = m_strokes.size();
    m_strokes.push_back(std::move(stroke));

    Op op;
    op.kind = Op::Kind::Add;
    op.index = index;
    pushUndo(std::move(op));
    return std::nullopt;
}

std::optional<std::string> Page::restore(Stroke stroke) {
    const std::size_t count = stroke.points.size();
    if (count < kMinPointsPerStroke)
        return std::string("штрих без точек");
    if (count > kMaxPointsPerStroke)
        return std::string("слишком много точек в штрихе");
    if (m_strokes.size() >= kMaxStrokesPerPage)
        return std::string("страница переполнена штрихами");
    if (m_pointCount + count > kMaxPointsPerPage)
        return std::string("страница переполнена точками");
    if (stroke.width < kMinWidth || stroke.width > kMaxWidth)
        return std::string("толщина вне допустимого диапазона");
    if (stroke.layer >= m_layers.size())
        return std::string("слой вне допустимого диапазона");

    Bounds bounds;
    for (Point& p : stroke.points) {
        if (p.x >= kPageWidth || p.y >= kPageHeight)
            return std::string("точка за пределами страницы");
        if (p.pressure > kMaxPressure)
            p.pressure = kMaxPressure;
        bounds.extend(p);
    }
    stroke.bounds = bounds;

    m_pointCount += count;
    m_strokes.push_back(std::move(stroke));
    return std::nullopt;
}

std::size_t Page::erase(std::span<const Point> path, std::uint16_t radius) {
    if (path.empty() || radius == 0)
        return 0;

    Bounds sweep;
    for (const Point& p : path)
        sweep.extend(p);
    sweep.inflate(radius);

    Op op;
    op.kind = Op::Kind::Erase;
    op.removed.reserve(8);

    for (std::size_t i = 0; i < m_strokes.size(); ++i) {
        const Stroke& stroke = m_strokes[i];
        // Ластик «рисует» кругом радиуса radius, штрих имеет полутолщину width/2.
        const double reach = static_cast<double>(radius) + static_cast<double>(stroke.width) * 0.5;
        Bounds hitBox = stroke.bounds;
        hitBox.inflate(static_cast<std::uint16_t>(std::ceil(reach)));
        if (!intersects(hitBox, sweep))
            continue;
        if (!strokeTouchesPath(stroke, path, reach))
            continue;
        op.removed.emplace_back(i, stroke);
    }

    if (op.removed.empty())
        return 0;

    const std::size_t removed = op.removed.size();
    for (auto it = op.removed.rbegin(); it != op.removed.rend(); ++it) {
        m_pointCount -= m_strokes[it->first].points.size();
        m_strokes.erase(m_strokes.begin() + static_cast<std::ptrdiff_t>(it->first));
    }

    pushUndo(std::move(op));
    return removed;
}

bool Page::undo() {
    if (m_undo.empty())
        return false;
    Op op = std::move(m_undo.back());
    m_undo.pop_back();
    revertOp(std::move(op));
    return true;
}

bool Page::redo() {
    if (m_redo.empty())
        return false;
    Op op = std::move(m_redo.back());
    m_redo.pop_back();
    applyOp(std::move(op));
    return true;
}

void Page::pushUndo(Op op) {
    m_undo.push_back(std::move(op));
    m_redo.clear();
}

void Page::applyOp(Op op) {
    switch (op.kind) {
    case Op::Kind::Add: {
        if (op.index > m_strokes.size())  // защита от рассинхронизации op-log
            break;
        m_pointCount += op.stroke.points.size();
        m_strokes.insert(m_strokes.begin() + static_cast<std::ptrdiff_t>(op.index),
                         std::move(op.stroke));
        break;
    }
    case Op::Kind::Erase: {
        // Индексы записаны по возрастанию и валидны на момент применения,
        // поэтому удаляем с конца.
        for (auto it = op.removed.rbegin(); it != op.removed.rend(); ++it) {
            if (it->first >= m_strokes.size())
                continue;
            m_pointCount -= m_strokes[it->first].points.size();
            m_strokes.erase(m_strokes.begin() + static_cast<std::ptrdiff_t>(it->first));
        }
        break;
    }
    case Op::Kind::Move: {
        for (const Moved& m : op.moved)
            if (m.index < m_strokes.size())
                m_strokes[m.index] = m.after;
        break;
    }
    }
    m_undo.push_back(std::move(op));
}

void Page::revertOp(Op op) {
    switch (op.kind) {
    case Op::Kind::Add: {
        if (op.index >= m_strokes.size())
            break;
        Stroke taken = std::move(m_strokes[op.index]);
        m_pointCount -= taken.points.size();
        m_strokes.erase(m_strokes.begin() + static_cast<std::ptrdiff_t>(op.index));
        op.stroke = std::move(taken);
        break;
    }
    case Op::Kind::Erase: {
        // Возвращаем по возрастанию индекса — так каждый встаёт на своё место.
        for (const auto& [index, stroke] : op.removed) {
            if (index > m_strokes.size())
                continue;
            m_pointCount += stroke.points.size();
            m_strokes.insert(m_strokes.begin() + static_cast<std::ptrdiff_t>(index), stroke);
        }
        break;
    }
    case Op::Kind::Move: {
        for (const Moved& m : op.moved)
            if (m.index < m_strokes.size())
                m_strokes[m.index] = m.before;
        break;
    }
    }
    m_redo.push_back(std::move(op));
}

// ------------------------------------------------------------ выделение

std::size_t Page::selectByRect(const Bounds& rect) noexcept {
    m_selection.clear();
    if (!rect.valid)
        return 0;
    for (std::size_t i = 0; i < m_strokes.size(); ++i)
        if (intersects(m_strokes[i].bounds, rect))
            m_selection.push_back(i);
    return m_selection.size();
}

std::size_t Page::selectByLasso(std::span<const Point> path, std::uint16_t radius) noexcept {
    m_selection.clear();
    if (path.empty() || radius == 0)
        return 0;
    for (std::size_t i = 0; i < m_strokes.size(); ++i) {
        const Stroke& stroke = m_strokes[i];
        if (stroke.bounds.valid && strokeTouchesPath(stroke, path, radius))
            m_selection.push_back(i);
    }
    return m_selection.size();
}

bool Page::moveSelection(std::int32_t dx, std::int32_t dy) {
    if (m_selection.empty())
        return false;

    Op op;
    op.kind = Op::Kind::Move;
    op.moved.reserve(m_selection.size());

    for (std::size_t index : m_selection) {
        if (index >= m_strokes.size())
            continue;
        Stroke after = m_strokes[index];
        Bounds bounds;
        for (Point& p : after.points) {
            const std::int64_t nx = std::clamp<std::int64_t>(
                static_cast<std::int64_t>(p.x) + dx, 0, kPageWidth - 1);
            const std::int64_t ny = std::clamp<std::int64_t>(
                static_cast<std::int64_t>(p.y) + dy, 0, kPageHeight - 1);
            p.x = static_cast<std::uint16_t>(nx);
            p.y = static_cast<std::uint16_t>(ny);
            bounds.extend(p);
        }
        after.bounds = bounds;

        Moved moved;
        moved.index = index;
        moved.before = m_strokes[index];
        moved.after = std::move(after);
        op.moved.push_back(std::move(moved));
    }

    if (op.moved.empty())
        return false;

    for (const Moved& m : op.moved)
        m_strokes[m.index] = m.after;
    pushUndo(std::move(op));
    return true;
}

std::size_t Page::deleteSelection() {
    if (m_selection.empty())
        return 0;

    Op op;
    op.kind = Op::Kind::Erase;
    op.removed.reserve(m_selection.size());
    for (std::size_t index : m_selection)
        if (index < m_strokes.size())
            op.removed.emplace_back(index, m_strokes[index]);
    m_selection.clear();

    if (op.removed.empty())
        return 0;

    const std::size_t removed = op.removed.size();
    for (auto it = op.removed.rbegin(); it != op.removed.rend(); ++it) {
        m_pointCount -= m_strokes[it->first].points.size();
        m_strokes.erase(m_strokes.begin() + static_cast<std::ptrdiff_t>(it->first));
    }
    pushUndo(std::move(op));
    return removed;
}

// ---------------------------------------------------------------- слои

std::string Page::layerName(std::size_t i) const noexcept {
    return i < m_layers.size() ? m_layers[i].name : std::string{};
}

bool Page::layerVisible(std::size_t i) const noexcept {
    return i < m_layers.size() && m_layers[i].visible;
}

bool Page::layerLocked(std::size_t i) const noexcept {
    return i < m_layers.size() && m_layers[i].locked;
}

bool Page::addLayer(std::string name) {
    if (m_layers.size() >= kMaxLayers)
        return false;
    m_layers.push_back(LayerInfo{std::move(name), true, false});
    m_activeLayer = m_layers.size() - 1;
    return true;
}

bool Page::removeLayer(std::size_t index) {
    if (m_layers.size() <= 1 || index >= m_layers.size())
        return false;
    for (const Stroke& s : m_strokes)
        if (s.layer == index)
            return false;   // можно удалить только пустой слой
    m_layers.erase(m_layers.begin() + static_cast<std::ptrdiff_t>(index));
    for (Stroke& s : m_strokes)
        if (s.layer > index)
            --s.layer;
    if (m_activeLayer >= m_layers.size())
        m_activeLayer = m_layers.size() - 1;
    else if (m_activeLayer > index)
        --m_activeLayer;
    return true;
}

bool Page::renameLayer(std::size_t index, std::string name) {
    if (index >= m_layers.size())
        return false;
    m_layers[index].name = std::move(name);
    return true;
}

void Page::setLayerVisible(std::size_t index, bool visible) noexcept {
    if (index < m_layers.size())
        m_layers[index].visible = visible;
}

bool Page::setLayerLocked(std::size_t index, bool locked) noexcept {
    if (index >= m_layers.size())
        return false;
    m_layers[index].locked = locked;
    return true;
}

bool Page::setActiveLayer(std::size_t index) noexcept {
    if (index >= m_layers.size() || m_layers[index].locked)
        return false;
    m_activeLayer = index;
    return true;
}

std::vector<Stroke> Page::visibleStrokes() const {
    std::vector<Stroke> out;
    out.reserve(m_strokes.size());
    for (const Stroke& s : m_strokes)
        if (s.layer < m_layers.size() && m_layers[s.layer].visible)
            out.push_back(s);
    return out;
}

Document::Document() : m_pages(1) {}

Page* Document::page(std::size_t index) noexcept {
    return index < m_pages.size() ? &m_pages[index] : nullptr;
}

const Page* Document::page(std::size_t index) const noexcept {
    return index < m_pages.size() ? &m_pages[index] : nullptr;
}

bool Document::addPage() {
    if (m_pages.size() >= kMaxPages)
        return false;
    m_pages.emplace_back();
    return true;
}

bool Document::removeLastPage() {
    if (m_pages.size() <= 1)
        return false;
    m_pages.pop_back();
    return true;
}

bool Document::removePage(std::size_t index) {
    if (m_pages.size() <= 1 || index >= m_pages.size())
        return false;
    m_pages.erase(m_pages.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

std::size_t Document::totalPoints() const noexcept {
    std::size_t total = 0;
    for (const Page& page : m_pages)
        total += page.pointCount();
    return total;
}

} // namespace euler::ink
