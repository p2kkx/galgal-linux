#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleHints>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include <KAboutData>
#include <KLocalizedContext>
#include <KLocalizedString>

#include "Settings.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("galgal-linux");
    QApplication::setOrganizationName(QStringLiteral("galgal"));
    QApplication::setApplicationName(QStringLiteral("galgal-linux"));
    QApplication::setDesktopFileName(QStringLiteral("org.galgal.linux"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("org.galgal.linux")));
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData about(QStringLiteral("galgal-linux"), i18n("galgal"), QStringLiteral("0.1.0"),
                     i18n("Photo and video gallery"), KAboutLicense::GPL_V3);
    KAboutData::setApplicationData(about);

    const auto applyTheme = [] {
        static constexpr Qt::ColorScheme schemes[] = {Qt::ColorScheme::Unknown, Qt::ColorScheme::Light, Qt::ColorScheme::Dark};
        QGuiApplication::styleHints()->setColorScheme(schemes[qBound(0, Settings::themeMode(), 2)]);
    };
    applyTheme();
    QObject::connect(Settings::self(), &Settings::themeModeChanged, &app, applyTheme);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
    qmlRegisterSingletonInstance("org.galgal.linux", 1, 0, "Settings", Settings::self());
    engine.loadFromModule("org.galgal.linux", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    return app.exec();
}
