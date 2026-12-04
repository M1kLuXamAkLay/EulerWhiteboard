#include "app/DocumentStore.h"

#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <optional>

#include "ink/codec.h"

namespace euler {
namespace {

QString colorToHex(std::uint32_t argb) {
    return QStringLiteral("#%1").arg(argb & 0xFFFFFFu, 6, 16, QLatin1Char('0'));
}

std::optional<std::uint32_t> colorFromHex(const QString& hex) {
    const QColor color(hex);
    if (!color.isValid())
        return std::nullopt;
    return (0xFFu << 24) | (std::uint32_t(color.red()) << 16) |
           (std::uint32_t(color.green()) << 8) | std::uint32_t(color.blue());
}

void setError(QString* error, const QString& text) {
    if (error)
        *error = text;
}

} // namespace

QJsonObject DocumentStore::strokeToJson(const ink::Stroke& stroke) {
    QJsonObject object;
    object.insert(QStringLiteral("tool"), static_cast<int>(stroke.tool));
    object.insert(QStringLiteral("layer"), static_cast<int>(stroke.layer));
    object.insert(QStringLiteral("color"), colorToHex(stroke.argb));
    object.insert(QStringLiteral("width"), static_cast<int>(stroke.width));
    object.insert(QStringLiteral("points"),
                  QString::fromStdString(ink::encodePointsBase64(stroke.points)));
    return object;
}

std::optional<ink::Stroke> DocumentStore::strokeFromJson(const QJsonObject& object) {
    const auto pointsText = object.value(QStringLiteral("points")).toString();
    if (pointsText.isEmpty())
        return std::nullopt;

    const auto points = ink::decodePointsBase64(
        pointsText.toStdString(), ink::kMaxPointsPerStroke);
    if (!points)
        return std::nullopt;

    const auto argb = colorFromHex(object.value(QStringLiteral("color")).toString());
    if (!argb)
        return std::nullopt;

    const int width = object.value(QStringLiteral("width")).toInt(-1);
    if (width < ink::kMinWidth || width > ink::kMaxWidth)
        return std::nullopt;

    const int tool = object.value(QStringLiteral("tool")).toInt(0);
    if (tool < 0 || tool > ink::kMaxToolId)
        return std::nullopt;

    const int layer = object.value(QStringLiteral("layer")).toInt(0);
    if (layer < 0 || layer >= static_cast<int>(ink::kMaxLayers))
        return std::nullopt;

    ink::Stroke stroke;
    stroke.points = *points;
    stroke.argb = *argb;
    stroke.width = static_cast<std::uint16_t>(width);
    stroke.layer = static_cast<std::uint16_t>(layer);
    stroke.tool = static_cast<ink::Tool>(tool);
    return stroke;
}

QJsonObject DocumentStore::toJson(const ink::Document& document) {
    QJsonArray pages;
    for (std::size_t i = 0; i < document.pageCount(); ++i) {
        QJsonArray strokes;
        if (const ink::Page* page = document.page(i)) {
            for (const ink::Stroke& stroke : page->strokes())
                strokes.append(strokeToJson(stroke));
        }
        QJsonArray layers;
        if (const ink::Page* page = document.page(i)) {
            for (std::size_t li = 0; li < page->layerCount(); ++li) {
                QJsonObject layerObject;
                layerObject.insert(QStringLiteral("name"),
                                   QString::fromStdString(page->layerName(li)));
                layerObject.insert(QStringLiteral("visible"), page->layerVisible(li));
                layerObject.insert(QStringLiteral("locked"), page->layerLocked(li));
                layers.append(layerObject);
            }
        }
        QJsonObject pageObject;
        pageObject.insert(QStringLiteral("strokes"), strokes);
        pageObject.insert(QStringLiteral("layers"), layers);
        pages.append(pageObject);
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QLatin1String(kFormatName));
    root.insert(QStringLiteral("version"), kFormatVersion);
    root.insert(QStringLiteral("pageWidth"), static_cast<int>(ink::kPageWidth));
    root.insert(QStringLiteral("pageHeight"), static_cast<int>(ink::kPageHeight));
    root.insert(QStringLiteral("pages"), pages);
    return root;
}

std::unique_ptr<ink::Document> DocumentStore::fromJson(const QJsonObject& root, QString* error) {
    if (root.value(QStringLiteral("format")).toString() != QLatin1String(kFormatName)) {
        setError(error, QStringLiteral("это не файл Euler Whiteboard"));
        return nullptr;
    }

    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (version != kFormatVersion) {
        setError(error, QStringLiteral("версия формата %1 не поддерживается").arg(version));
        return nullptr;
    }

    // Размер страницы зашит в модель: другой A4-стандарт требует миграции.
    const int width = root.value(QStringLiteral("pageWidth")).toInt(ink::kPageWidth);
    const int height = root.value(QStringLiteral("pageHeight")).toInt(ink::kPageHeight);
    if (width != ink::kPageWidth || height != ink::kPageHeight) {
        setError(error, QStringLiteral("несовпадение размера страницы: %1x%2").arg(width).arg(height));
        return nullptr;
    }

    const QJsonValue pagesValue = root.value(QStringLiteral("pages"));
    if (!pagesValue.isArray()) {
        setError(error, QStringLiteral("в файле нет массива pages"));
        return nullptr;
    }

    const QJsonArray pages = pagesValue.toArray();
    if (pages.isEmpty()) {
        setError(error, QStringLiteral("в файле нет страниц"));
        return nullptr;
    }
    if (static_cast<std::size_t>(pages.size()) > ink::kMaxPages) {
        setError(error, QStringLiteral("слишком много страниц: %1").arg(pages.size()));
        return nullptr;
    }

    auto document = std::make_unique<ink::Document>();
    while (document->pageCount() < static_cast<std::size_t>(pages.size()))
        document->addPage();

    int skipped = 0;
    for (int pageIndex = 0; pageIndex < pages.size(); ++pageIndex) {
        const QJsonObject pageObject = pages.at(pageIndex).toObject();
        const QJsonArray strokes = pageObject.value(QStringLiteral("strokes")).toArray();
        ink::Page* page = document->page(static_cast<std::size_t>(pageIndex));
        if (!page)
            continue;

        // Слои восстанавливаются до штрихов: штрих ссылается на индекс слоя.
        const QJsonArray layers = pageObject.value(QStringLiteral("layers")).toArray();
        const int layerCount = std::min(static_cast<int>(layers.size()),
                                        static_cast<int>(ink::kMaxLayers));
        while (page->layerCount() < static_cast<std::size_t>(layerCount))
            page->addLayer(QStringLiteral("Слой").toStdString());
        for (int li = 0; li < layerCount; ++li) {
            const QJsonObject layerObject = layers.at(li).toObject();
            const std::size_t idx = static_cast<std::size_t>(li);
            page->renameLayer(idx, layerObject.value(QStringLiteral("name")).toString().toStdString());
            page->setLayerVisible(idx, layerObject.value(QStringLiteral("visible")).toBool(true));
            page->setLayerLocked(idx, layerObject.value(QStringLiteral("locked")).toBool(false));
        }

        for (const QJsonValue& value : strokes) {
            const auto stroke = strokeFromJson(value.toObject());
            if (!stroke || page->restore(*stroke).has_value()) {
                ++skipped;   // повреждённый штрих не роняет открытие документа
                continue;
            }
        }
    }

    if (skipped > 0)
        setError(error, QStringLiteral("пропущено повреждённых штрихов: %1").arg(skipped));
    return document;
}

bool DocumentStore::save(const ink::Document& document, const QString& path, QString* error) {
    if (path.isEmpty()) {
        setError(error, QStringLiteral("пустой путь к файлу"));
        return false;
    }

    const QJsonDocument json(toJson(document));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("не удалось открыть на запись: %1").arg(file.errorString()));
        return false;
    }
    if (file.write(json.toJson(QJsonDocument::Compact)) < 0) {
        setError(error, QStringLiteral("ошибка записи: %1").arg(file.errorString()));
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("не удалось зафиксировать файл: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

std::unique_ptr<ink::Document> DocumentStore::load(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("не удалось открыть: %1").arg(file.errorString()));
        return nullptr;
    }

    QJsonParseError parseError{};
    const QJsonDocument json = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("битый JSON: %1").arg(parseError.errorString()));
        return nullptr;
    }
    if (!json.isObject()) {
        setError(error, QStringLiteral("корень файла должен быть объектом"));
        return nullptr;
    }
    return fromJson(json.object(), error);
}

} // namespace euler
