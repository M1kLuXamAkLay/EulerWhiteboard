#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineUrlScheme>
#include <QWebEngineView>

#include <memory>

#include "app/SchemeHandler.h"
#include "app/WebRoot.h"
#include "bridge/DocumentBridge.h"

#ifndef EULER_VERSION
#define EULER_VERSION "0.0.1"
#endif

namespace {

constexpr auto kScheme = "euler";
constexpr auto kHost = "app";

// Схема регистрируется строго до создания QApplication — иначе QtWebEngine
// её молча проигнорирует.
void registerEulerScheme() {
    // \u0421\u043a\u043e\u0431\u043a\u0438: \u0441 \u043a\u0440\u0443\u0433\u043b\u044b\u043c\u0438 \u0441\u043a\u043e\u0431\u043a\u0430\u043c\u0438 \u0432\u044b\u0440\u0430\u0436\u0435\u043d\u0438\u0435 \u0438\u043d\u0430\u0447\u0435 \u0440\u0430\u0437\u0431\u0438\u0440\u0430\u0435\u0442\u0441\u044f \u043a\u0430\u043a
    // \u043e\u0431\u044a\u044f\u0432\u043b\u0435\u043d\u0438\u0435 \u0444\u0443\u043d\u043a\u0446\u0438\u0438 (most vexing parse).
    QWebEngineUrlScheme scheme{QByteArray(kScheme)};
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    scheme.setFlags(QWebEngineUrlScheme::Flag::LocalScheme |
                    QWebEngineUrlScheme::Flag::LocalAccessAllowed |
                    QWebEngineUrlScheme::Flag::SecureScheme);   // secure context для JS API
    QWebEngineUrlScheme::registerScheme(scheme);
}

void tuneSettings(QWebEngineSettings* settings) {
    settings->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    settings->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
    settings->setAttribute(QWebEngineSettings::ScrollAnimatorEnabled, false);
    settings->setAttribute(QWebEngineSettings::Accelerated2dCanvasEnabled, true);
    settings->setAttribute(QWebEngineSettings::WebGLEnabled, true);
}

QUrl appUrl() {
    return QUrl(QStringLiteral("%1://%2/index.html").arg(QLatin1String(kScheme),
                                                         QLatin1String(kHost)));
}

} // namespace

int main(int argc, char* argv[]) {
    QElapsedTimer boot;
    boot.start();

    // QtWebEngine требует общий OpenGL-контекст; выставляется до QApplication.
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    registerEulerScheme();

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Euler Whiteboard"));
    QApplication::setOrganizationName(QStringLiteral("Euler"));
    QApplication::setApplicationVersion(QStringLiteral(EULER_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Euler Whiteboard — доска на Qt6 + WebEngine"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption webRootOption(
        {QStringLiteral("w"), QStringLiteral("web-root")},
        QStringLiteral("Каталог веб-слоя (режим разработки, вместо вшитого qrc)."),
        QStringLiteral("dir"));
    const QCommandLineOption devToolsOption(
        QStringLiteral("devtools"),
        QStringLiteral("Открыть Chromium DevTools и разрешить remote debugging на :9222."));
    parser.addOption(webRootOption);
    parser.addOption(devToolsOption);
    parser.process(app);

    if (parser.isSet(devToolsOption))
        qputenv("QTWEBENGINE_REMOTE_DEBUGGING", "9222");

    std::unique_ptr<euler::WebRoot> root;
    if (parser.isSet(webRootOption)) {
        const QString directory = parser.value(webRootOption);
        qInfo() << "web root:" << directory;
        root = euler::WebRoot::createDir(directory);
    } else {
        root = euler::WebRoot::createQrc(QStringLiteral(":/web"));
    }

    // Off-the-record профиль: никакого дискового состояния Chromium.
    // Настройки и документ живут в C++, не в localStorage.
    auto* profile = new QWebEngineProfile(&app);
    profile->setHttpCacheType(QWebEngineProfile::NoCache);
    profile->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);

    // Без родителя: владение переходит к профилю.
    profile->installUrlSchemeHandler(QByteArray(kScheme), new euler::SchemeHandler(root.get()));

    auto* view = new QWebEngineView;
    auto* page = new QWebEnginePage(profile, view);
    view->setPage(page);
    tuneSettings(view->settings());

    auto* bridge = new euler::DocumentBridge(view);
    auto* channel = new QWebChannel(page);
    channel->registerObject(QStringLiteral("euler"), bridge);
    page->setWebChannel(channel);

    QMainWindow window;
    window.setCentralWidget(view);
    window.setMinimumSize(960, 680);
    window.resize(1440, 900);
    window.setWindowTitle(QStringLiteral("Euler Whiteboard"));

    QObject::connect(bridge, &euler::DocumentBridge::statusChanged, &window,
                     [&window, bridge](const QString&) {
                         window.setWindowTitle(
                             QStringLiteral("Euler Whiteboard — %1").arg(bridge->displayName()));
                     });

    QObject::connect(bridge, &euler::DocumentBridge::errorRaised, &window,
                     [](const QString& code, const QString& message) {
                         qWarning() << "bridge error:" << code << message;
                     });

    QObject::connect(view, &QWebEngineView::loadFinished, [&boot](bool ok) {
        qInfo() << "loadFinished" << ok << "in" << boot.elapsed() << "ms";
    });

    window.show();
    view->load(appUrl());

    return app.exec();
}
