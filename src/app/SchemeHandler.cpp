#include "app/SchemeHandler.h"

#include <QBuffer>
#include <QFile>
#include <QStringList>
#include <QUrl>
#include <QWebEngineUrlRequestJob>

#include <optional>

#include "app/WebRoot.h"

namespace euler {
namespace {

// Нормализует путь из URL. std::nullopt — любая попытка выйти за корень.
std::optional<QString> sanitizePath(QString decodedPath) {
    if (decodedPath.contains(QChar(u'\0')))
        return std::nullopt;
    decodedPath.replace(QLatin1Char('\\'), QLatin1Char('/'));

    QStringList safe;
    const QStringList parts = decodedPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    safe.reserve(parts.size());
    for (const QString& part : parts) {
        if (part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return std::nullopt;
        safe.append(part);
    }
    if (safe.isEmpty())
        return QStringLiteral("index.html");
    return safe.join(QLatin1Char('/'));
}

} // namespace

SchemeHandler::SchemeHandler(const WebRoot* root, QObject* parent)
    : QWebEngineUrlSchemeHandler(parent), m_root(root) {}

void SchemeHandler::requestStarted(QWebEngineUrlRequestJob* job) {
    if (m_root == nullptr) {
        job->fail(QWebEngineUrlRequestJob::RequestFailed);
        return;
    }

    const QUrl url = job->requestUrl();
    if (url.host() != QLatin1String("app")) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    const std::optional<QString> path = sanitizePath(url.path(QUrl::FullyDecoded));
    if (!path) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    QByteArray data;
    QString contentType;

    if (const auto fromRoot = m_root->read(*path)) {
        data = *fromRoot;
        contentType = m_root->contentType(*path);
    } else if (*path == QLatin1String("qtwebchannel.js")) {
        // qwebchannel.js живёт в ресурсах QtWebChannel; кладём его в тот же
        // origin, иначе CSP script-src 'self' его заблокирует.
        QFile file(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
        if (!file.open(QIODevice::ReadOnly)) {
            job->fail(QWebEngineUrlRequestJob::RequestFailed);
            return;
        }
        data = file.readAll();
        contentType = QStringLiteral("text/javascript; charset=utf-8");
    } else {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    // Владелец буфера — job: Qt читает устройство до его уничтожения.
    auto* buffer = new QBuffer(job);
    buffer->setData(data);
    if (!buffer->open(QIODevice::ReadOnly)) {
        job->fail(QWebEngineUrlRequestJob::RequestFailed);
        return;
    }
    job->reply(contentType.toUtf8(), buffer);
}

} // namespace euler
