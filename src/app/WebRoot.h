#pragma once

#include <QByteArray>
#include <QString>

#include <memory>
#include <optional>

namespace euler {

// Источник статики веб-слоя. Две реализации:
//   * каталог на диске — режим разработки (--web-root), правки без пересборки;
//   * qrc — прод-сборка, всё вшито в бинарник.
// Контракт read(): path уже нормализован (относительный, без ".." и ведущего '/').
class WebRoot {
public:
    virtual ~WebRoot() = default;

    virtual std::optional<QByteArray> read(const QString& path) const = 0;

    // Content-Type по расширению; неизвестное — application/octet-stream.
    QString contentType(const QString& path) const;

    static std::unique_ptr<WebRoot> createDir(const QString& directory);
    static std::unique_ptr<WebRoot> createQrc(const QString& prefix);
};

} // namespace euler
