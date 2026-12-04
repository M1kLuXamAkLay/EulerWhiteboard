// Модель документа: страницы, слои и штрихи. Qt-free by design — тестируется
// обычным компилятором без графического окружения.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ink/point.h"

namespace euler::ink {

inline constexpr std::uint16_t kMinWidth = 2;    // 0.2 мм
inline constexpr std::uint16_t kMaxWidth = 2000; // 200 мм

inline constexpr std::size_t kMaxPointsPerPage = 2'000'000;
inline constexpr std::size_t kMaxStrokesPerPage = 20'000;
inline constexpr std::size_t kMaxPages = 512;
inline constexpr std::size_t kMaxLayers = 16;

enum class Tool : std::uint8_t { Pen = 0, Highlighter = 1 };
inline constexpr std::uint8_t kMaxToolId = static_cast<std::uint8_t>(Tool::Highlighter);

struct Bounds {
    std::uint16_t minX = 0;
    std::uint16_t minY = 0;
    std::uint16_t maxX = 0;
    std::uint16_t maxY = 0;
    bool valid = false;

    void extend(const Point& p) noexcept {
        if (!valid) {
            minX = maxX = p.x;
            minY = maxY = p.y;
            valid = true;
            return;
        }
        if (p.x < minX) minX = p.x;
        if (p.x > maxX) maxX = p.x;
        if (p.y < minY) minY = p.y;
        if (p.y > maxY) maxY = p.y;
    }

    // Расширение на margin в единицах 0.1 мм, с насыщением по границам страницы.
    void inflate(std::uint16_t margin) noexcept {
        if (!valid) return;
        minX = static_cast<std::uint16_t>(minX > margin ? minX - margin : 0);
        minY = static_cast<std::uint16_t>(minY > margin ? minY - margin : 0);
        maxX = static_cast<std::uint16_t>(maxX + margin > kPageWidth ? kPageWidth : maxX + margin);
        maxY = static_cast<std::uint16_t>(maxY + margin > kPageHeight ? kPageHeight : maxY + margin);
    }
};

inline bool intersects(const Bounds& a, const Bounds& b) noexcept {
    if (!a.valid || !b.valid) return false;
    return a.minX <= b.maxX && b.minX <= a.maxX && a.minY <= b.maxY && b.minY <= a.maxY;
}

struct Stroke {
    std::vector<Point> points;
    std::uint32_t argb = 0xFF2E1C20u;
    std::uint16_t width = 30;   // 0.1 мм
    std::uint16_t layer = 0;    // индекс слоя
    Tool tool = Tool::Pen;
    Bounds bounds;              // пересчитывается в Page::add(), снаружи не править
};

// Метаданные слоя. Структура слоёв не входит в ink-историю (undo касается только
// штрихов), как в Microsoft Whiteboard: панель слоёв живёт отдельно от Undo/Redo.
struct LayerInfo {
    std::string name;
    bool visible = true;
    bool locked = false;
};

// Одна страница. История операций локальна для страницы (undo не переходит
// между страницами), это соответствует поведению Microsoft Whiteboard.
class Page {
public:
    // Валидирует и добавляет штрих в активный слой. При ошибке страница не меняется.
    std::optional<std::string> add(Stroke stroke);
    // Для загрузки файла: штрих уже несёт свой слой — не перезаписываем layer,
    // не проверяем блокировку и не пишем в историю (файл — точка отсчёта).
    std::optional<std::string> restore(Stroke stroke);

    // Удаляет штрихи, пересекающие путь ластика. Возвращает число удалённых.
    // Сложность O(|path| * Σ|stroke|) в худшем случае, отсечение по bbox.
    std::size_t erase(std::span<const Point> path, std::uint16_t radius);

    bool undo();
    bool redo();

    bool canUndo() const noexcept { return !m_undo.empty(); }
    bool canRedo() const noexcept { return !m_redo.empty(); }
    const std::vector<Stroke>& strokes() const noexcept { return m_strokes; }
    std::size_t pointCount() const noexcept { return m_pointCount; }

    // --- выделение и трансформация ---
    // Выбирает штрихи, чей bbox пересекает прямоугольник. Возвращает число выбранных.
    std::size_t selectByRect(const Bounds& rect) noexcept;
    // Выбирает штрихи, касающиеся пути (лассо). Возвращает число выбранных.
    std::size_t selectByLasso(std::span<const Point> path, std::uint16_t radius) noexcept;
    void clearSelection() noexcept { m_selection.clear(); }
    const std::vector<std::size_t>& selection() const noexcept { return m_selection; }
    bool hasSelection() const noexcept { return !m_selection.empty(); }
    // Сдвигает выделение на (dx, dy) в 0.1 мм, с зажимом по границам страницы.
    // Undoable. Возвращает false, если выделение пустое или ничего не сдвинулось.
    bool moveSelection(std::int32_t dx, std::int32_t dy);
    // Удаляет выделенные штрихи (undoable). Возвращает число удалённых.
    std::size_t deleteSelection();

    // --- слои ---
    std::size_t layerCount() const noexcept { return m_layers.size(); }
    std::string layerName(std::size_t i) const noexcept;
    bool layerVisible(std::size_t i) const noexcept;
    bool layerLocked(std::size_t i) const noexcept;
    bool addLayer(std::string name);                 // в конец, активным
    bool removeLayer(std::size_t index);             // только пустой слой
    bool renameLayer(std::size_t index, std::string name);
    void setLayerVisible(std::size_t index, bool visible) noexcept;
    bool setLayerLocked(std::size_t index, bool locked) noexcept;
    bool setActiveLayer(std::size_t index) noexcept; // false, если заблокирован
    std::size_t activeLayer() const noexcept { return m_activeLayer; }
    // Штрихи видимых слоёв в порядке отрисовки (для рендера и экспорта).
    std::vector<Stroke> visibleStrokes() const;

private:
    struct Moved {
        std::size_t index = 0;
        Stroke before;
        Stroke after;
    };

    struct Op {
        enum class Kind : std::uint8_t { Add, Erase, Move } kind = Kind::Add;
        std::size_t index = 0;                               // Add
        Stroke stroke;                                       // Add: payload для redo
        std::vector<std::pair<std::size_t, Stroke>> removed; // Erase: по возрастанию индекса
        std::vector<Moved> moved;                            // Move: по возрастанию индекса
    };

    void pushUndo(Op op);
    void applyOp(Op op);
    void revertOp(Op op);

    std::vector<Stroke> m_strokes;
    std::vector<Op> m_undo;
    std::vector<Op> m_redo;
    std::size_t m_pointCount = 0;

    std::vector<LayerInfo> m_layers{LayerInfo{"Слой 1"}};
    std::size_t m_activeLayer = 0;
    std::vector<std::size_t> m_selection;
};

// Документ = упорядоченный набор страниц. Всегда содержит хотя бы одну.
class Document {
public:
    Document();

    std::size_t pageCount() const noexcept { return m_pages.size(); }
    Page* page(std::size_t index) noexcept;
    const Page* page(std::size_t index) const noexcept;

    // Добавляет пустую страницу в конец. false — достигнут kMaxPages.
    bool addPage();
    // Удаляет последнюю страницу. false — осталась бы ноль страниц.
    bool removeLastPage();
    // Удаляет страницу по индексу (последнюю удалить нельзя).
    bool removePage(std::size_t index);

    std::size_t totalPoints() const noexcept;

private:
    std::vector<Page> m_pages;
};

} // namespace euler::ink
