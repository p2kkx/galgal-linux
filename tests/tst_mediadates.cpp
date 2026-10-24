#include <QTest>
#include <QDateTime>

#include "MediaDates.h"

static qint64 local(int y, int mo, int d, int h = 0, int mi = 0, int s = 0)
{
    return QDateTime(QDate(y, mo, d), QTime(h, mi, s)).toMSecsSinceEpoch();
}

class tst_MediaDates : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void fileNameFormats_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<qint64>("expected");
        QTest::newRow("img") << "IMG_20231005_123456.jpg" << local(2023, 10, 5, 12, 34, 56);
        QTest::newRow("spaced") << "2023-10-05 12.34.56.jpg" << local(2023, 10, 5, 12, 34, 56);
        QTest::newRow("whatsapp") << "IMG-20231005-WA0001.jpg" << local(2023, 10, 5);
        QTest::newRow("pixel") << "PXL_20240101_000000123.jpg" << local(2024, 1, 1);
    }
    void fileNameFormats()
    {
        QFETCH(QString, name);
        QFETCH(qint64, expected);
        const auto r = MediaDates::fromFileName(name, QDate(2025, 1, 1));
        QVERIFY(r.has_value());
        QCOMPARE(*r, expected);
    }
    void fileNameRejects()
    {
        const QDate today(2025, 1, 1);
        QVERIFY(!MediaDates::fromFileName("1234567890.jpg", today));
        QVERIFY(!MediaDates::fromFileName("IMG_20250103_101010.jpg", today)); // day after tomorrow
        QVERIFY(MediaDates::fromFileName("IMG_20250102_101010.jpg", today)); // tomorrow is allowed
    }
    void exifWithOffset()
    {
        const auto r = MediaDates::fromExif("2023:10:05 12:34:56", "+02:00");
        QVERIFY(r);
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(*r, QTimeZone::UTC), QDateTime(QDate(2023, 10, 5), QTime(10, 34, 56), QTimeZone::UTC));
    }
    void exifWithoutOffsetIsLocal()
    {
        const auto r = MediaDates::fromExif("2023:10:05 12:34:56", {});
        QVERIFY(r);
        QCOMPARE(*r, local(2023, 10, 5, 12, 34, 56));
    }
    void exifInvalid()
    {
        QVERIFY(!MediaDates::fromExif("0000:00:00 00:00:00", {}));
        QVERIFY(!MediaDates::fromExif("", {}));
    }
    void smartFallsBack()
    {
        QCOMPARE(MediaDates::smart(42, "IMG_20231005_123456.jpg", 7), 42);
        QCOMPARE(MediaDates::smart(std::nullopt, "IMG_20231005_123456.jpg", 7), local(2023, 10, 5, 12, 34, 56));
        QCOMPARE(MediaDates::smart(std::nullopt, "foo.jpg", 7), 7);
    }
};

QTEST_GUILESS_MAIN(tst_MediaDates)
#include "tst_mediadates.moc"
