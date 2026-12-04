#include "app/WebRoot.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace euler {
namespace {

class DirWebRoot final : public WebRoot {
public:
    explicit DirWebRoot(const QDir& dir)
        : m_dir(dir)
        , m_canonicalRoot(QFileInfo(dir.absolutePath()).canonicalFilePath()) {}

    std::optional<QByteArray> read(const QString& path) const override {
        if (m_canonicalRoot.isEmpty())
            return std::nullopt;

        // Defense-in-depth: канонизация отсекает симлинки, ведущие за пределы корня,
        // которые нормализация ".." не ловит.
        const QString canonical = QFileInfo(m_dir.absoluteFilePath(path)).canonicalFilePath();
        if (canonical.isEmpty())
            return std::nullopt;
        if (canonical != m_canonicalRoot &&
            !canonical.startsWith(m_canonicalRoot + QLatin1Char('/')))
            return std::nullopt;

        QFile file(canonical);
        if (!file.open(QIODevice::ReadOnly))
            return std::nullopt;
        return file.readAll();
    }

private:
    QDir m_dir;
    QString m_canonicalRoot;
};

class QrcWebRoot final : public WebRoot {
public:
    explicit QrcWebRoot(const QString& prefix) : m_prefix(prefix) {}

    std::optional<QByteArray> read(const QString& path) const override {
        QFile file(m_prefix + QLatin1Char('/') + path);
        if (!file.open(QIODevice::ReadOnly))
            return std::nullopt;
        return file.readAll();
    }

private:
    QString m_prefix;
};

} // namespace

QString WebRoot::contentType(const QString& path) const {
    if (path.endsWith(QLatin1String(".html"))) return QStringLiteral("text/html; charset=utf-8");
    if (path.endsWith(QLatin1String(".css")))  return QStringLiteral("text/css; charset=utf-8");
    if (path.endsWith(QLatin1String(".js")))   return QStringLiteral("text/javascript; charset=utf-8");
    if (path.endsWith(QLatin1String(".json"))) return QStringLiteral("application/json");
    if (path.endsWith(QLatin1String(".svg")))  return QStringLiteral("image/svg+xml");
    if (path.endsWith(QLatin1String(".png")))  return QStringLiteral("image/png");
    if (path.endsWith(QLatin1String(".ico")))  return QStringLiteral("image/x-icon");
    if (path.endsWith(QLatin1String(".woff2"))) return QStringLiteral("font/woff2");
    if (path.endsWith(QLatin1String(".woff")))  return QStringLiteral("font/woff");
    return QStringLiteral("application/octet-stream");
}

std::unique_ptr<WebRoot> WebRoot::createDir(const QString& directory) {
    return std::make_unique<DirWebRoot>(QDir(directory));
}

std::unique_ptr<WebRoot> WebRoot::createQrc(const QString& prefix) {
    return std::make_unique<QrcWebRoot>(prefix);
}

} // namespace euler
