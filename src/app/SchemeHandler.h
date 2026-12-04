#pragma once

#include <QWebEngineUrlSchemeHandler>

namespace euler {

class WebRoot;

// Отдаёт euler://app/<path> из WebRoot плюс /qtwebchannel.js из ресурсов Qt.
// Схема зарегистрирована как secure + local, поэтому страница работает
// в secure context (crypto, OffscreenCanvas) без HTTP-сервера.
class SchemeHandler final : public QWebEngineUrlSchemeHandler {
    Q_OBJECT
public:
    explicit SchemeHandler(const WebRoot* root, QObject* parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob* job) override;

private:
    const WebRoot* m_root;
};

} // namespace euler
