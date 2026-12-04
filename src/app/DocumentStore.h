#pragma once

#include <QJsonObject>
#include <QString>

#include <memory>
#include <optional>

#include "ink/document.h"

namespace euler {

// Сериализация документа в JSON (формат файла .ewb).
//
//   {"format":"euler-whiteboard","version":1,
//    "pages":[{"strokes":[{"tool":0,"color":"#2e1c20","width":30,"points":"<base64>"}]}]}
//
// Ширина хранится в единицах 0.1 мм (целое), координаты — в base64-точках
// того же формата, что и на проводе: никаких потерь на float.
class DocumentStore {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatName = "euler-whiteboard";

    static QJsonObject toJson(const ink::Document& document);

    // Возвращает nullptr и заполняет error при структурной ошибке.
    static std::unique_ptr<ink::Document> fromJson(const QJsonObject& root, QString* error);

    // Атомарная запись (QSaveFile): прерывание не портит существующий файл.
    static bool save(const ink::Document& document, const QString& path, QString* error);
    static std::unique_ptr<ink::Document> load(const QString& path, QString* error);

private:
    static QJsonObject strokeToJson(const ink::Stroke& stroke);
    // std::nullopt — штрих невалиден и должен быть пропущен.
    static std::optional<ink::Stroke> strokeFromJson(const QJsonObject& object);
};

} // namespace euler
