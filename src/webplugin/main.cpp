// SPDX-License-Identifier: GPL-3.0-or-later
// Runs one HTML plugin in a browser page without a window. Started by the app like any other
// plugin program, so that a plugin that hangs or crashes takes nothing else down.
//   kachel-webplugin <name> <page.html> -port … -pluginUUID … -registerEvent … -info …
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>

using namespace Qt::StringLiterals;

class PluginPage : public QWebEnginePage
{
    Q_OBJECT
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel, const QString &message, int line, const QString &source) override
    {
        QTextStream(stdout) << QUrl(source).fileName() << ':' << line << ": " << message << Qt::endl;
    }
    QWebEnginePage *createWindow(WebWindowType) override
    {
        return nullptr; // there is no screen to show it on
    }
};

int main(int argc, char **argv)
{
    // Nothing is ever shown, so don't connect to the desktop and leave the graphics card alone.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-gpu --disable-background-timer-throttling --disable-renderer-backgrounding");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"kachel"_s);
    const QStringList arguments = app.arguments();
    const auto option = [&arguments](const QString &name) {
        const qsizetype index = arguments.indexOf(name);
        return index < 0 ? QString() : arguments.value(index + 1);
    };
    if (arguments.size() < 3) {
        return 2;
    }

    QWebEngineProfile profile(arguments.at(1));
    PluginPage page(&profile);
    QWebEngineSettings *settings = page.settings();
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    settings->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
    page.setVisible(true); // hidden pages get their timers slowed down

    const QJsonArray connectArguments{option(u"-port"_s), option(u"-pluginUUID"_s), option(u"-registerEvent"_s), option(u"-info"_s)};
    const QString script = u"connectElgatoStreamDeckSocket(...%1)"_s.arg(QString::fromUtf8(QJsonDocument(connectArguments).toJson(QJsonDocument::Compact)));
    QObject::connect(&page, &QWebEnginePage::loadFinished, &app, [&](bool ok) {
        if (!ok) {
            QTextStream(stdout) << "The page cannot be loaded" << Qt::endl;
            app.exit(1);
            return;
        }
        page.runJavaScript(script);
    });
    QObject::connect(&page, &QWebEnginePage::renderProcessTerminated, &app, [&] {
        app.exit(1);
    });
    page.load(QUrl::fromLocalFile(arguments.at(2)));
    return app.exec();
}

#include "main.moc"
