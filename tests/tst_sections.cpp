#include <QTest>
#include <KLocalizedString>
#include <QLocale>

#include "Sections.h"

static MediaRecord at(const QDate &d, const QString &name = QStringLiteral("x.jpg"))
{
    MediaRecord r;
    r.name = name;
    r.smartMs = QDateTime(d, QTime(12, 0)).toMSecsSinceEpoch();
    r.exifTakenMs = r.smartMs;
    r.mtimeMs = r.smartMs;
    r.birthMs = r.smartMs;
    return r;
}

class tst_Sections : public QObject
{
    Q_OBJECT
    const QDate today{2026, 10, 24};
private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void labelsByAge()
    {
        const QList<MediaRecord> list{at(today), at(today.addDays(-1)), at(today.addDays(-10)), at(today.addDays(-40))};
        const auto s = buildSections(list, SortMode::Smart, today);
        QCOMPARE(s.size(), 4);
        QCOMPARE(s[0].label, QStringLiteral("Today"));
        QCOMPARE(s[1].label, QStringLiteral("Yesterday"));
        QCOMPARE(s[2].label, QLocale().toString(today.addDays(-10), QStringLiteral("dddd, d. MMMM yyyy")));
        QCOMPARE(s[3].label, QLocale().toString(today.addDays(-40), QStringLiteral("MMMM yyyy")));
        QCOMPARE(s[3].firstIndex, 3);
        QCOMPARE(s[0].anchorMs, list[0].smartMs);
    }
    void thirtyDaysIsStillADay()
    {
        const auto s = buildSections({at(today.addDays(-30)), at(today.addDays(-31))}, SortMode::Smart, today);
        QCOMPARE(s.size(), 2);
        QCOMPARE(s[0].label, QLocale().toString(today.addDays(-30), QStringLiteral("dddd, d. MMMM yyyy")));
        QCOMPARE(s[1].label, QLocale().toString(today.addDays(-31), QStringLiteral("MMMM yyyy")));
    }
    void sameMonthOlderThan30DaysIsOneSection()
    {
        const auto s = buildSections({at(QDate(2026, 8, 20)), at(QDate(2026, 8, 3))}, SortMode::Smart, today);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].count, 2);
    }
    void sameDayIsOneSection()
    {
        const auto s = buildSections({at(today), at(today)}, SortMode::Smart, today);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].count, 2);
    }
    void nameSortUsesInitials()
    {
        const auto s = buildSections({at(today, "apfel.jpg"), at(today, "Birne.jpg"), at(today, "Banane.jpg"), at(today, "_x.jpg")},
                                     SortMode::Name, today);
        QCOMPARE(s.size(), 3);
        QCOMPARE(s[0].label, QStringLiteral("A"));
        QCOMPARE(s[1].label, QStringLiteral("B"));
        QCOMPARE(s[1].count, 2);
        QCOMPARE(s[2].label, QStringLiteral("#"));
    }
    void fileModifiedUsesMtime()
    {
        MediaRecord r = at(today);
        r.mtimeMs = QDateTime(today.addDays(-1), QTime(12, 0)).toMSecsSinceEpoch();
        const auto s = buildSections({r}, SortMode::FileModified, today);
        QCOMPARE(s[0].label, QStringLiteral("Yesterday"));
    }
};

QTEST_GUILESS_MAIN(tst_Sections)
#include "tst_sections.moc"
