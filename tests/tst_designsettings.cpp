#include <KLocalizedString>
#include <QFile>
#include <QXmlStreamReader>
#include <QSet>
#include <QTest>
#include <cmath>

#include "DesignPalettes.h"
#include "SettingsCatalog.h"

namespace {
double luminance(const QColor &c)
{
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
}

class tst_DesignSettings : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void designStyleIsClamped()
    {
        QCOMPARE(DesignPalettes::clampStyle(0), 0);
        QCOMPARE(DesignPalettes::clampStyle(1), 1);
        QCOMPARE(DesignPalettes::clampStyle(2), 2);
        QCOMPARE(DesignPalettes::clampStyle(-5), 0); // invalid values fall back to "System"
        QCOMPARE(DesignPalettes::clampStyle(99), 0);
        QVERIFY(!DesignPalettes::isCustom(0));
        QVERIFY(DesignPalettes::isCustom(1));
        QVERIFY(DesignPalettes::isCustom(2));
        QVERIFY(DesignPalettes::palette(0).isEmpty()); // System: the desktop theme decides
    }
    void everyStyleDefinesAllColorRolesWithReadableContrast()
    {
        for (const int style : {1, 2}) {
            const auto p = DesignPalettes::palette(style);
            for (const QString &role : DesignPalettes::colorRoles()) {
                QVERIFY2(p.contains(role) && p.value(role).isValid(), qPrintable(QString("style %1 lacks %2").arg(style).arg(role)));
            }
            QVERIFY(p.size() == DesignPalettes::colorRoles().size());
            auto c = [&](const char *r) { return p.value(QString::fromLatin1(r)); };
            for (const char *bg : {"background", "alternateBackground", "card"}) {
                QVERIFY2(contrast(c("text"), c(bg)) >= 4.5, qPrintable(QString("style %1: text on %2 = %3").arg(style).arg(bg).arg(contrast(c("text"), c(bg)))));
                QVERIFY2(contrast(c("link"), c(bg)) >= 4.5, qPrintable(QString("style %1: link on %2").arg(style).arg(bg)));
                QVERIFY2(contrast(c("disabledText"), c(bg)) >= 3.0, qPrintable(QString("style %1: disabled on %2").arg(style).arg(bg)));
            }
            QVERIFY2(contrast(c("highlightedText"), c("highlight")) >= 4.5, qPrintable(QString("style %1: highlighted text").arg(style)));
            QVERIFY(c("background") != c("highlight"));
        }
        // the dark one is dark, the light one is light
        QVERIFY(luminance(DesignPalettes::palette(1).value("background")) > 0.5);
        QVERIFY(luminance(DesignPalettes::palette(2).value("background")) < 0.1);
        QVERIFY(DesignPalettes::cornerRadius(1) > 0 && DesignPalettes::cornerRadius(2) > 0);
        QCOMPARE(DesignPalettes::cornerRadius(0), 0);
    }
    void settingsSectionsCoverEverySetting()
    {
        QFile f(QString(SOURCE_DIR) + "/../src/app/Settings.kcfg");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QSet<QString> inFile;
        QXmlStreamReader xml(&f);
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("entry")) {
                inFile.insert(xml.attributes().value("name").toString());
            }
        }
        QVERIFY(inFile.size() > 20);
        const QStringList keys = SettingsCatalog::allKeys();
        QCOMPARE(QSet<QString>(keys.begin(), keys.end()).size(), int(keys.size())); // no setting in two sections
        for (const QString &k : std::as_const(inFile)) {
            QVERIFY2(keys.contains(k), qPrintable("not assigned to a section: " + k));
        }
        for (const QString &k : keys) {
            QVERIFY2(inFile.contains(k), qPrintable("stale entry: " + k));
        }
        // every visible section has at least one setting and a title
        for (const auto section : {SettingsCatalog::Appearance, SettingsCatalog::Library, SettingsCatalog::Nextcloud, SettingsCatalog::Analysis, SettingsCatalog::Backup}) {
            QVERIFY(!SettingsCatalog::keysIn(section).isEmpty());
            QVERIFY(!SettingsCatalog::title(section).isEmpty());
            QVERIFY(!SettingsCatalog::iconName(section).isEmpty());
        }
        QCOMPARE(SettingsCatalog::section("designStyle"), SettingsCatalog::Appearance);
        QCOMPARE(SettingsCatalog::section("ncServer"), SettingsCatalog::Nextcloud);
        QCOMPARE(SettingsCatalog::section("mapZoom"), SettingsCatalog::Hidden); // view state, not a setting to show
    }
};

QTEST_GUILESS_MAIN(tst_DesignSettings)
#include "tst_designsettings.moc"
