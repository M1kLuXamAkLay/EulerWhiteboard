#include "bridge/DocumentBridge.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <optional>

#include "app/DocumentStore.h"
#include "ink/codec.h"
#include "ink/export.h"

#ifndef EULER_VERSION
#define EULER_VERSION "0.0.1"
#endif

namespace euler {
namespace {

std::optional<std::uint32_t> parseColor(const QString& hex) {
    if (hex.size() != 7 || !hex.startsWith(QLatin1Char('#')))
        return std::nullopt;
    const QColor color(hex);
    if (!color.isValid())
        return std::nullopt;
    return (0xFFu << 24) | (std::uint32_t(color.red()) << 16) |
           (std::uint32_t(color.green()) << 8) | std::uint32_t(color.blue());
}

QString documentsDirectory() {
    QString directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (directory.isEmpty())
        directory = QDir::homePath();
    return directory;
}

} // namespace

DocumentBridge::DocumentBridge(QObject* parent) : QObject(parent) {}

QString DocumentBridge::version() const {
    return QStringLiteral(EULER_VERSION);
}

int DocumentBridge::pageCount() const {
    return static_cast<int>(m_document.pageCount());
}

ink::Page* DocumentBridge::pageAt(int pageIndex) {
    if (pageIndex < 0)
        return nullptr;
    return m_document.page(static_cast<std::size_t>(pageIndex));
}

const ink::Page* DocumentBridge::pageAt(int pageIndex) const {
    if (pageIndex < 0)
        return nullptr;
    return m_document.page(static_cast<std::size_t>(pageIndex));
}

QVariantMap DocumentBridge::ok() {
    QVariantMap map;
    map.insert(QStringLiteral("ok"), true);
    return map;
}

QVariantMap DocumentBridge::encodeStroke(const ink::Stroke& stroke) {
    QVariantMap map;
    map.insert(QStringLiteral("points"),
               QString::fromStdString(ink::encodePointsBase64(stroke.points)));
    map.insert(QStringLiteral("color"),
               QStringLiteral("#%1").arg(stroke.argb & 0xFFFFFFu, 6, 16, QLatin1Char('0')));
    map.insert(QStringLiteral("width"), stroke.width / 10.0);   // обратно в миллиметры
    map.insert(QStringLiteral("tool"), static_cast<int>(stroke.tool));
    return map;
}

void DocumentBridge::fail(const QString& code, const QString& message) {
    qWarning() << "bridge:" << code << message;
    emit errorRaised(code, message);
}

void DocumentBridge::markChanged(int pageIndex) {
    if (!m_dirty) {
        m_dirty = true;
        emit dirtyChanged();
    }
    emit documentChanged(pageIndex);
    emit statusChanged(displayName());
}

void DocumentBridge::setPath(const QString& path) {
    m_path = QDir::toNativeSeparators(path);
    emit documentPathChanged();   // displayName читает m_path, поэтому тот же сигнал
}

QString DocumentBridge::displayName() const {
    if (m_path.isEmpty())
        return QStringLiteral("Без имени");
    return QFileInfo(m_path).completeBaseName();
}

// ---------------------------------------------------------------- чтение

void DocumentBridge::requestStrokes(int token, int pageIndex) {
    const ink::Page* page = pageAt(pageIndex);
    if (!page) {
        QVariantMap map{{QStringLiteral("ok"), false}};
        map.insert(QStringLiteral("error"), QStringLiteral("страница %1 не существует").arg(pageIndex));
        emit actionFinished(token, map);
        return;
    }

    const auto visible = page->visibleStrokes();
    QVariantList list;
    list.reserve(static_cast<int>(visible.size()));
    for (const ink::Stroke& stroke : visible)
        list.append(encodeStroke(stroke));

    QVariantMap map = ok();
    map.insert(QStringLiteral("pageIndex"), pageIndex);
    map.insert(QStringLiteral("strokes"), list);
    map.insert(QStringLiteral("canUndo"), page->canUndo());
    map.insert(QStringLiteral("canRedo"), page->canRedo());
    emit actionFinished(token, map);
}

// --------------------------------------------------------------- чернила

void DocumentBridge::commitStroke(int token, int pageIndex, const QString& pointsBase64,
                                 const QString& colorHex, double widthMm, int toolId) {
    QVariantMap map{{QStringLiteral("ok"), false}};

    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("страница %1 не существует").arg(pageIndex));
        fail(QStringLiteral("bad_page"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    const auto points = ink::decodePointsBase64(pointsBase64.toStdString(),
                                                ink::kMaxPointsPerStroke);
    if (!points || points->size() < ink::kMinPointsPerStroke) {
        map.insert(QStringLiteral("error"), QStringLiteral("штрих не содержит ни одной точки"));
        fail(QStringLiteral("bad_payload"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    const auto argb = parseColor(colorHex);
    if (!argb) {
        map.insert(QStringLiteral("error"), QStringLiteral("цвет %1 не разобран").arg(colorHex));
        fail(QStringLiteral("bad_color"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    if (toolId < 0 || toolId > ink::kMaxToolId) {
        map.insert(QStringLiteral("error"),
                   QStringLiteral("инструмент %1 не поддерживается").arg(toolId));
        fail(QStringLiteral("bad_tool"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    if (!std::isfinite(widthMm)) {
        map.insert(QStringLiteral("error"), QStringLiteral("толщина не является числом"));
        fail(QStringLiteral("bad_width"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    ink::Stroke stroke;
    stroke.points = *points;
    stroke.argb = *argb;
    stroke.width = static_cast<std::uint16_t>(
        std::clamp(std::round(widthMm * 10.0), double(ink::kMinWidth), double(ink::kMaxWidth)));
    stroke.tool = static_cast<ink::Tool>(toolId);

    if (const auto error = page->add(std::move(stroke))) {
        map.insert(QStringLiteral("error"), QString::fromStdString(*error));
        fail(QStringLiteral("rejected"), map.value(QStringLiteral("error")).toString());
        emit actionFinished(token, map);
        return;
    }

    markChanged(pageIndex);

    map = ok();
    map.insert(QStringLiteral("stroke"), encodeStroke(page->strokes().back()));
    map.insert(QStringLiteral("strokeCount"), static_cast<int>(page->strokes().size()));
    map.insert(QStringLiteral("canUndo"), page->canUndo());
    map.insert(QStringLiteral("canRedo"), page->canRedo());
    emit actionFinished(token, map);
}

void DocumentBridge::eraseStrokes(int token, int pageIndex, const QString& pointsBase64,
                                 double radiusMm) {
    QVariantMap map{{QStringLiteral("ok"), false}};

    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("страница %1 не существует").arg(pageIndex));
        emit actionFinished(token, map);
        return;
    }

    const auto path = ink::decodePointsBase64(pointsBase64.toStdString(),
                                             ink::kMaxPointsPerStroke);
    if (!path || path->empty()) {
        map.insert(QStringLiteral("error"), QStringLiteral("пустой путь ластика"));
        emit actionFinished(token, map);
        return;
    }

    if (!std::isfinite(radiusMm) || radiusMm <= 0.0) {
        map.insert(QStringLiteral("error"), QStringLiteral("радиус ластика некорректен"));
        emit actionFinished(token, map);
        return;
    }

    const auto radius = static_cast<std::uint16_t>(
        std::clamp(std::round(radiusMm * 10.0), 1.0, double(ink::kMaxWidth)));

    const std::size_t removed = page->erase(*path, radius);
    if (removed > 0)
        markChanged(pageIndex);

    map = ok();
    map.insert(QStringLiteral("removed"), static_cast<int>(removed));
    map.insert(QStringLiteral("strokeCount"), static_cast<int>(page->strokes().size()));
    emit actionFinished(token, map);
}

// --------------------------------------------------------------- история

void DocumentBridge::undo(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }

    const bool changed = page->undo();
    if (changed)
        markChanged(pageIndex);

    map = ok();
    map.insert(QStringLiteral("changed"), changed);
    map.insert(QStringLiteral("canUndo"), page->canUndo());
    map.insert(QStringLiteral("canRedo"), page->canRedo());
    emit actionFinished(token, map);
}

void DocumentBridge::redo(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }

    const bool changed = page->redo();
    if (changed)
        markChanged(pageIndex);

    map = ok();
    map.insert(QStringLiteral("changed"), changed);
    map.insert(QStringLiteral("canUndo"), page->canUndo());
    map.insert(QStringLiteral("canRedo"), page->canRedo());
    emit actionFinished(token, map);
}

// --------------------------------------------------------------- страницы

void DocumentBridge::addPage(int token) {
    if (!m_document.addPage()) {
        fail(QStringLiteral("page_limit"), QStringLiteral("достигнут предел страниц"));
        emit actionFinished(token, QVariantMap{{QStringLiteral("ok"), false}});
        return;
    }

    if (!m_dirty) {
        m_dirty = true;
        emit dirtyChanged();
    }
    emit pageCountChanged();
    emit documentReplaced();
    emit statusChanged(displayName());

    QVariantMap map = ok();
    map.insert(QStringLiteral("pageCount"), pageCount());
    emit actionFinished(token, map);
}

void DocumentBridge::removePage(int token, int pageIndex) {
    if (pageIndex < 0 || !m_document.removePage(static_cast<std::size_t>(pageIndex))) {
        fail(QStringLiteral("cannot_remove"),
             QStringLiteral("нельзя удалить страницу %1").arg(pageIndex));
        emit actionFinished(token, QVariantMap{{QStringLiteral("ok"), false}});
        return;
    }

    if (!m_dirty) {
        m_dirty = true;
        emit dirtyChanged();
    }
    emit pageCountChanged();
    emit documentReplaced();
    emit statusChanged(displayName());

    QVariantMap map = ok();
    map.insert(QStringLiteral("pageCount"), pageCount());
    emit actionFinished(token, map);
}

// ----------------------------------------------------------------- файлы

void DocumentBridge::save(int token) {
    if (m_path.isEmpty()) {
        saveAs(token);
        return;
    }

    QString error;
    if (!DocumentStore::save(m_document, m_path, &error)) {
        fail(QStringLiteral("save_failed"), error);
        QVariantMap map{{QStringLiteral("ok"), false}};
        map.insert(QStringLiteral("error"), error);
        emit actionFinished(token, map);
        return;
    }

    if (m_dirty) {
        m_dirty = false;
        emit dirtyChanged();
    }
    emit statusChanged(displayName());

    QVariantMap map = ok();
    map.insert(QStringLiteral("path"), m_path);
    emit actionFinished(token, map);
}

void DocumentBridge::saveAs(int token) {
    const QString suggested = m_path.isEmpty()
        ? QDir(documentsDirectory()).filePath(displayName() + QStringLiteral(".ewb"))
        : m_path;

    const QString path = QFileDialog::getSaveFileName(
        nullptr, QStringLiteral("Сохранить доску"), suggested,
        QStringLiteral("Euler Whiteboard (*.ewb)"));
    if (path.isEmpty()) {
        QVariantMap map = ok();
        map.insert(QStringLiteral("cancelled"), true);
        emit actionFinished(token, map);
        return;
    }

    QString error;
    if (!DocumentStore::save(m_document, path, &error)) {
        fail(QStringLiteral("save_failed"), error);
        QVariantMap map{{QStringLiteral("ok"), false}};
        map.insert(QStringLiteral("error"), error);
        emit actionFinished(token, map);
        return;
    }

    setPath(path);
    if (m_dirty) {
        m_dirty = false;
        emit dirtyChanged();
    }
    emit statusChanged(displayName());

    QVariantMap map = ok();
    map.insert(QStringLiteral("path"), m_path);
    emit actionFinished(token, map);
}

void DocumentBridge::openDocument(int token) {
    const QString path = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("Открыть доску"), documentsDirectory(),
        QStringLiteral("Euler Whiteboard (*.ewb);;Все файлы (*)"));
    if (path.isEmpty()) {
        QVariantMap map = ok();
        map.insert(QStringLiteral("cancelled"), true);
        emit actionFinished(token, map);
        return;
    }

    QString error;
    auto loaded = DocumentStore::load(path, &error);
    if (!loaded) {
        fail(QStringLiteral("open_failed"), error);
        QVariantMap map{{QStringLiteral("ok"), false}};
        map.insert(QStringLiteral("error"), error);
        emit actionFinished(token, map);
        return;
    }

    m_document = std::move(*loaded);
    setPath(path);
    if (m_dirty) {
        m_dirty = false;
        emit dirtyChanged();
    }

    // Мягкая ошибка: часть штрихов могла быть пропущена, но документ открыт.
    if (!error.isEmpty())
        emit errorRaised(QStringLiteral("partial_load"), error);

    emit pageCountChanged();
    emit documentReplaced();
    emit statusChanged(displayName());

    QVariantMap map = ok();
    map.insert(QStringLiteral("pageCount"), pageCount());
    map.insert(QStringLiteral("path"), m_path);
    emit actionFinished(token, map);
}

// ------------------------------------------------------- выделение/слои

static std::uint16_t clampCoord(int value, std::uint16_t limit) {
    return static_cast<std::uint16_t>(std::clamp(value, 0, static_cast<int>(limit)));
}

void DocumentBridge::selectByRect(int token, int pageIndex, int minX, int minY, int maxX, int maxY) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    ink::Bounds rect;
    rect.minX = clampCoord(minX, ink::kPageWidth - 1);
    rect.minY = clampCoord(minY, ink::kPageHeight - 1);
    rect.maxX = clampCoord(maxX, ink::kPageWidth - 1);
    rect.maxY = clampCoord(maxY, ink::kPageHeight - 1);
    rect.valid = true;
    map = ok();
    map.insert(QStringLiteral("count"), static_cast<int>(page->selectByRect(rect)));
    emit actionFinished(token, map);
}

void DocumentBridge::moveSelection(int token, int pageIndex, int dx, int dy) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    const bool changed = page->moveSelection(dx, dy);
    if (changed)
        markChanged(pageIndex);
    map = ok();
    map.insert(QStringLiteral("changed"), changed);
    map.insert(QStringLiteral("canUndo"), page->canUndo());
    emit actionFinished(token, map);
}

void DocumentBridge::deleteSelection(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    const std::size_t removed = page->deleteSelection();
    if (removed > 0)
        markChanged(pageIndex);
    map = ok();
    map.insert(QStringLiteral("removed"), static_cast<int>(removed));
    map.insert(QStringLiteral("strokeCount"), static_cast<int>(page->strokes().size()));
    emit actionFinished(token, map);
}

void DocumentBridge::clearSelection(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    page->clearSelection();
    emit actionFinished(token, ok());
}

void DocumentBridge::requestLayers(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    QVariantList layers;
    for (std::size_t i = 0; i < page->layerCount(); ++i) {
        QVariantMap layer;
        layer.insert(QStringLiteral("name"), QString::fromStdString(page->layerName(i)));
        layer.insert(QStringLiteral("visible"), page->layerVisible(i));
        layer.insert(QStringLiteral("locked"), page->layerLocked(i));
        layer.insert(QStringLiteral("active"), i == page->activeLayer());
        layers.append(layer);
    }
    map = ok();
    map.insert(QStringLiteral("layers"), layers);
    map.insert(QStringLiteral("active"), static_cast<int>(page->activeLayer()));
    emit actionFinished(token, map);
}

void DocumentBridge::addLayer(int token, int pageIndex, const QString& name) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    if (!page->addLayer(name.toStdString())) {
        map.insert(QStringLiteral("error"), QStringLiteral("достигнут предел слоёв"));
        emit actionFinished(token, map);
        return;
    }
    markChanged(pageIndex);
    emit actionFinished(token, ok());
}

void DocumentBridge::removeLayer(int token, int pageIndex, int layerIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page || layerIndex < 0 ||
        !page->removeLayer(static_cast<std::size_t>(layerIndex))) {
        map.insert(QStringLiteral("error"), QStringLiteral("нельзя удалить слой"));
        emit actionFinished(token, map);
        return;
    }
    markChanged(pageIndex);
    emit actionFinished(token, ok());
}

void DocumentBridge::renameLayer(int token, int pageIndex, int layerIndex, const QString& name) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page || layerIndex < 0 ||
        !page->renameLayer(static_cast<std::size_t>(layerIndex), name.toStdString())) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такого слоя"));
        emit actionFinished(token, map);
        return;
    }
    markChanged(pageIndex);
    emit actionFinished(token, ok());
}

void DocumentBridge::setLayerVisible(int token, int pageIndex, int layerIndex, bool visible) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page || layerIndex < 0) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такого слоя"));
        emit actionFinished(token, map);
        return;
    }
    page->setLayerVisible(static_cast<std::size_t>(layerIndex), visible);
    markChanged(pageIndex);
    emit actionFinished(token, ok());
}

void DocumentBridge::setLayerLocked(int token, int pageIndex, int layerIndex, bool locked) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page || layerIndex < 0 ||
        !page->setLayerLocked(static_cast<std::size_t>(layerIndex), locked)) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такого слоя"));
        emit actionFinished(token, map);
        return;
    }
    markChanged(pageIndex);
    emit actionFinished(token, ok());
}

void DocumentBridge::setActiveLayer(int token, int pageIndex, int layerIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    ink::Page* page = pageAt(pageIndex);
    if (!page || layerIndex < 0 ||
        !page->setActiveLayer(static_cast<std::size_t>(layerIndex))) {
        map.insert(QStringLiteral("error"), QStringLiteral("слой недоступен"));
        emit actionFinished(token, map);
        return;
    }
    emit actionFinished(token, ok());
}

void DocumentBridge::exportSvg(int token, int pageIndex) {
    QVariantMap map{{QStringLiteral("ok"), false}};
    const ink::Page* page = pageAt(pageIndex);
    if (!page) {
        map.insert(QStringLiteral("error"), QStringLiteral("нет такой страницы"));
        emit actionFinished(token, map);
        return;
    }
    map = ok();
    map.insert(QStringLiteral("svg"), QString::fromStdString(ink::exportSvg(*page)));
    emit actionFinished(token, map);
}

} // namespace euler
