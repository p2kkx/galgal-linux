#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumExporter.h"
#include "AlbumRepository.h"
#include "CloudThumbnails.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"

namespace {

quint32 crc32(const QByteArray &data)
{
    quint32 crc = 0xffffffffu;
    for (const char c : data) {
        crc ^= static_cast<quint8>(c);
        for (int k = 0; k < 8; ++k) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
        }
    }
    return ~crc;
}

quint32 le32(const QByteArray &b, int at)
{
    return quint8(b[at]) | quint8(b[at + 1]) << 8 | quint8(b[at + 2]) << 16 | quint32(quint8(b[at + 3])) << 24;
}
quint16 le16(const QByteArray &b, int at)
{
    return quint8(b[at]) | quint8(b[at + 1]) << 8;
}

struct ZipEntry {
    QString name;
    quint16 method;
    quint32 crc, compressed, size;
    QByteArray data;
};

// Minimal reader: end of central directory → central directory → local data
QList<ZipEntry> readZip(const QString &path, bool *ok)
{
    *ok = false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray all = f.readAll();
    const int eocd = all.lastIndexOf(QByteArray("PK\x05\x06", 4));
    if (eocd < 0) {
        return {};
    }
    const int count = le16(all, eocd + 10);
    int at = int(le32(all, eocd + 16));
    QList<ZipEntry> out;
    for (int i = 0; i < count; ++i) {
        if (all.mid(at, 4) != QByteArray("PK\x01\x02", 4)) {
            return {};
        }
        ZipEntry e;
        e.method = le16(all, at + 10);
        e.crc = le32(all, at + 16);
        e.compressed = le32(all, at + 20);
        e.size = le32(all, at + 24);
        const int nameLen = le16(all, at + 28), extraLen = le16(all, at + 30), commentLen = le16(all, at + 32);
        const int local = int(le32(all, at + 42));
        e.name = QString::fromUtf8(all.mid(at + 46, nameLen));
        if (all.mid(local, 4) != QByteArray("PK\x03\x04", 4)) {
            return {};
        }
        const int dataAt = local + 30 + le16(all, local + 26) + le16(all, local + 28);
        e.data = all.mid(dataAt, int(e.compressed));
        out << e;
        at += 46 + nameLen + extraLen + commentLen;
    }
    *ok = true;
    return out;
}

}

class tst_AlbumExport : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 localPicture(const QString &name, const QByteArray &content)
    {
        const QString path = work.filePath("src_" + name);
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(content);
        f.close();
        MediaRecord r;
        r.path = path;
        r.folder = work.path();
        r.name = name;
        r.size = content.size();
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static qint64 cloudPicture(const FakeNextcloud &nc, const QString &remote)
    {
        MediaRecord r;
        r.path = "nextcloud:" + remote;
        r.folder = "nextcloud:" + remote.left(remote.lastIndexOf('/'));
        r.name = remote.mid(remote.lastIndexOf('/') + 1);
        r.size = nc.file(remote).size();
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        MediaRepository().updateCloud(id, 1, remote, nc.etagOf(remote), 0);
        return id;
    }
    std::unique_ptr<CloudThumbnails> cloud(const FakeNextcloud &nc)
    {
        return std::make_unique<CloudThumbnails>(work.filePath(QString("cc%1").arg(counter)), work.filePath(QString("pp%1").arg(counter)),
                                                 [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); });
    }
    static AlbumExporter::Progress always() { return [](int, int) { return true; }; }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("x%1.db").arg(++counter)))); }

    void folderExportCopiesLocalAndCloud()
    {
        FakeNextcloud nc;
        nc.putFile("/F/cloud.jpg", "CLOUDBYTES");
        AlbumRepository albums("pc");
        const qint64 album = albums.create("Urlaub 2026");
        albums.addMedia(album, {localPicture("local.jpg", "LOCALBYTES"), cloudPicture(nc, "/F/cloud.jpg")});
        auto c = cloud(nc);
        AlbumExporter ex(albums, c.get());
        int lastDone = 0, lastTotal = 0;
        const auto r = ex.toFolder(album, work.filePath("out"), [&](int done, int total) {
            lastDone = done;
            lastTotal = total;
            return true;
        });
        QCOMPARE(r.exported, 2);
        QCOMPARE(r.failed, 0);
        QCOMPARE(r.skipped, 0);
        QCOMPARE(r.path, work.filePath("out/Urlaub 2026"));
        QCOMPARE(lastTotal, 2);
        QCOMPARE(lastDone, 2);
        QFile a(work.filePath("out/Urlaub 2026/local.jpg"));
        QVERIFY(a.open(QIODevice::ReadOnly));
        QCOMPARE(a.readAll(), QByteArray("LOCALBYTES"));
        QFile b(work.filePath("out/Urlaub 2026/cloud.jpg"));
        QVERIFY(b.open(QIODevice::ReadOnly));
        QCOMPARE(b.readAll(), QByteArray("CLOUDBYTES"));
        // temporary downloads do not pile up
        QVERIFY(QDir(work.filePath(QString("cc%1/full").arg(counter))).entryList(QDir::Files).isEmpty());
        // exporting again into the same place never overwrites
        const auto again = ex.toFolder(album, work.filePath("out"), always());
        QCOMPARE(again.exported, 2);
        QVERIFY(QFile::exists(work.filePath("out/Urlaub 2026/local (2).jpg")));
    }
    void zipIsStoredAndReadable()
    {
        FakeNextcloud nc;
        nc.putFile("/F/cloud.jpg", QByteArray("CLOUD") + QByteArray(100000, 'c'));
        AlbumRepository albums("pc");
        const qint64 album = albums.create("Ärger & 100%");
        albums.addMedia(album, {localPicture("a.jpg", "AAAA"), localPicture("umlaut ü.jpg", "BB"), cloudPicture(nc, "/F/cloud.jpg")});
        auto c = cloud(nc);
        AlbumExporter ex(albums, c.get());
        const QString zip = work.filePath("album.zip");
        const auto r = ex.toZip(album, zip, always());
        QCOMPARE(r.exported, 3);
        QCOMPARE(r.path, zip);
        bool ok = false;
        const auto entries = readZip(zip, &ok);
        QVERIFY(ok);
        QCOMPARE(entries.size(), 3);
        QMap<QString, ZipEntry> byName;
        for (const auto &e : entries) {
            byName.insert(e.name, e);
            QCOMPARE(e.method, quint16(0)); // stored, not compressed
            QCOMPARE(e.compressed, e.size);
            QCOMPARE(e.crc, crc32(e.data));
        }
        QVERIFY(byName.contains("Ärger & 100%/a.jpg"));
        QCOMPARE(byName["Ärger & 100%/a.jpg"].data, QByteArray("AAAA"));
        QVERIFY(byName.contains("Ärger & 100%/umlaut ü.jpg"));
        QCOMPARE(byName["Ärger & 100%/cloud.jpg"].size, quint32(100005));
        // an independent reader agrees, if there is one
        if (QProcess::execute("sh", {"-c", "command -v unzip >/dev/null"}) == 0) {
            QCOMPARE(QProcess::execute("unzip", {"-tqq", zip}), 0);
        }
    }
    void cancelRemovesPartialZipAndFolderCopy()
    {
        AlbumRepository albums("pc");
        const qint64 album = albums.create("A");
        albums.addMedia(album, {localPicture("1.jpg", "1"), localPicture("2.jpg", "2"), localPicture("3.jpg", "3")});
        AlbumExporter ex(albums, nullptr);
        const QString zip = work.filePath("cancel.zip");
        const auto r = ex.toZip(album, zip, [](int done, int) { return done < 1; });
        QVERIFY(r.cancelled);
        QVERIFY(!QFile::exists(zip));
        QVERIFY(QDir(work.path()).entryList({"cancel.zip*", "*.part"}, QDir::Files | QDir::Hidden).isEmpty());
        const auto f = ex.toFolder(album, work.filePath("cancelled"), [](int done, int) { return done < 1; });
        QVERIFY(f.cancelled);
        QCOMPARE(f.exported, 1); // what was copied before the cancel stays: it is a plain folder
    }
    void unavailableItemsAreSkippedAndFailuresDontStop()
    {
        FakeNextcloud nc;
        nc.putFile("/F/gone.jpg", "x");
        nc.putFile("/F/ok.jpg", "OK");
        AlbumRepository albums("pc");
        const qint64 album = albums.create("A");
        const qint64 gone = cloudPicture(nc, "/F/gone.jpg");
        const qint64 ok = cloudPicture(nc, "/F/ok.jpg");
        albums.addMedia(album, {gone, ok, localPicture("l.jpg", "L")});
        MediaRepository().removeByPaths({"nextcloud:/F/gone.jpg"}); // entry stays, picture unknown now
        auto c = cloud(nc);
        AlbumExporter ex(albums, c.get());
        nc.setOffline(true); // the cloud picture cannot be fetched
        const auto r = ex.toFolder(album, work.filePath("out2"), always());
        QCOMPARE(r.skipped, 1);
        QCOMPARE(r.failed, 1);
        QCOMPARE(r.exported, 1);
        QVERIFY(QFile::exists(work.filePath("out2/A/l.jpg")));
    }
    void duplicateNamesGetSuffixInZip()
    {
        AlbumRepository albums("pc");
        const qint64 album = albums.create("A");
        const qint64 a = localPicture("same.jpg", "ONE");
        QDir().mkpath(work.filePath("sub"));
        const QString p2 = work.filePath("sub/same.jpg");
        QFile f(p2);
        f.open(QIODevice::WriteOnly);
        f.write("TWO!!");
        f.close();
        MediaRecord r;
        r.path = p2;
        r.folder = work.filePath("sub");
        r.name = "same.jpg";
        r.size = 5; // another size: a different entry in the album
        r.type = MediaType::Photo;
        const qint64 b = MediaRepository().upsert(r);
        albums.addMedia(album, {a, b});
        AlbumExporter ex(albums, nullptr);
        QVERIFY(ex.toZip(album, work.filePath("dup.zip"), always()).exported == 2);
        bool ok = false;
        const auto entries = readZip(work.filePath("dup.zip"), &ok);
        QVERIFY(ok);
        QStringList names;
        for (const auto &e : entries) {
            names << e.name;
        }
        names.sort();
        QCOMPARE(names, (QStringList{"A/same (2).jpg", "A/same.jpg"}));
    }
    void oddAlbumNamesBecomeSafeFolderNames()
    {
        AlbumRepository albums("pc");
        const qint64 album = albums.create("a/b:c");
        albums.addMedia(album, {localPicture("p.jpg", "P")});
        AlbumExporter ex(albums, nullptr);
        const auto r = ex.toFolder(album, work.filePath("odd"), always());
        QCOMPARE(r.path, work.filePath("odd/a_b_c"));
        QVERIFY(QFile::exists(work.filePath("odd/a_b_c/p.jpg")));
    }
};

QTEST_GUILESS_MAIN(tst_AlbumExport)
#include "tst_albumexport.moc"
