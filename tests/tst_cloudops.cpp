#include <QTimeZone>
#include <KLocalizedString>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include "CloudOps.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "MetadataReader.h"

class tst_CloudOps : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    static constexpr qint64 kMtime = 1600000000;

    QByteArray jpegBytes(int w = 60, int h = 40)
    {
        QImage img(w, h, QImage::Format_RGB32);
        img.fill(QColor(10, 120, 200));
        const QString p = work.filePath(QString("gen%1.jpg").arg(++counter));
        Q_ASSERT(img.save(p, "JPEG", 90));
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }
    int orientationOf(const QByteArray &bytes)
    {
        const QString p = work.filePath(QString("o%1.jpg").arg(++counter));
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        f.write(bytes);
        f.close();
        return MetadataReader::read(p).orientation;
    }
    qint64 addRow(const MediaRecord &r) { return MediaRepository().upsert(r); }
    MediaRecord cloudRow(const FakeNextcloud &nc, const QString &remote, MediaType type = MediaType::Photo)
    {
        MediaRecord r;
        r.path = "nextcloud:" + remote;
        r.folder = "nextcloud:" + remote.left(remote.lastIndexOf('/'));
        r.name = QFileInfo(remote).fileName();
        r.type = type;
        r.source = 1;
        r.remotePath = remote;
        r.remoteEtag = nc.etagOf(remote);
        r.size = nc.file(remote).size();
        r.mtimeMs = kMtime * 1000;
        r.id = addRow(r);
        MediaRepository().updateCloud(r.id, 1, remote, r.remoteEtag, 0);
        return r;
    }
    static WebDavClient client(const FakeNextcloud &nc) { return WebDavClient(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("db%1.db").arg(++counter)))); }

    void rotateKeepsServerMtimeAndEtagChecked()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpegBytes(), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        MediaRecord row = cloudRow(nc, "/P/a.jpg");
        const QString oldEtag = nc.etagOf("/P/a.jpg");
        const auto r = ops.rotate(row, true);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(orientationOf(nc.file("/P/a.jpg")), 6);
        QCOMPARE(nc.mtimeOf("/P/a.jpg"), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        QVERIFY(nc.etagOf("/P/a.jpg") != oldEtag);
        const MediaRecord after = *repo.get(row.id);
        QCOMPARE(after.remoteEtag, nc.etagOf("/P/a.jpg"));
        QCOMPARE(after.size, nc.file("/P/a.jpg").size());
        // somebody else changed the file meanwhile: refuse, leave the server alone
        row = after;
        nc.putFile("/P/a.jpg", jpegBytes(30, 30), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        const QByteArray theirs = nc.file("/P/a.jpg");
        const auto bad = ops.rotate(row, false);
        QVERIFY(!bad.ok);
        QVERIFY(!bad.error.isEmpty());
        QCOMPARE(nc.file("/P/a.jpg"), theirs);
    }
    void rotateLocalPlusCloudRotatesTheLocalCopyOnly()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpegBytes());
        const QString local = work.filePath("local.jpg");
        QFile f(local);
        f.open(QIODevice::WriteOnly);
        f.write(jpegBytes());
        f.close();
        MediaRecord r;
        r.path = local;
        r.folder = work.path();
        r.name = "local.jpg";
        r.source = 2;
        r.remotePath = "/P/a.jpg";
        r.id = addRow(r);
        MediaRepository().updateCloud(r.id, 2, "/P/a.jpg", "", 0);
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        nc.clearRequests();
        QVERIFY(ops.rotate(*repo.get(r.id), true).ok);
        QCOMPARE(MetadataReader::read(local).orientation, 6);
        QCOMPARE(nc.requestCount(), 0); // the sync client carries the change to the server
    }
    void replaceFromFileKeepsMtimeAndUploadCopyUsesEditSuffix()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpegBytes(), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        const MediaRecord row = cloudRow(nc, "/P/a.jpg");
        const QString edited = work.filePath("edited.jpg");
        QFile f(edited);
        f.open(QIODevice::WriteOnly);
        f.write(jpegBytes(20, 10));
        f.close();
        QVERIFY(ops.replaceFromFile(row, edited).ok);
        QCOMPARE(QImage::fromData(nc.file("/P/a.jpg")).size(), QSize(20, 10));
        QCOMPARE(nc.mtimeOf("/P/a.jpg"), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        const auto c1 = ops.uploadCopy(row, edited);
        const auto c2 = ops.uploadCopy(row, edited);
        QVERIFY(c1.ok && c2.ok);
        QCOMPARE(c1.path, QString("/P/a_edit.jpg"));
        QCOMPARE(c2.path, QString("/P/a_edit2.jpg"));
        QVERIFY(nc.exists("/P/a_edit.jpg") && nc.exists("/P/a_edit2.jpg"));
        QVERIFY(repo.byFolderPrefix("nextcloud:/P").contains("nextcloud:/P/a_edit.jpg")); // visible at once
    }
    void removeCloudOnlyDeletesRowAndSidecar()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", QByteArray(50, 'v'));
        nc.putFile("/V/.thumb_clip.mp4.jpg", QByteArray(5, 't'));
        nc.putFile("/V/keep.jpg", "x");
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        const MediaRecord row = cloudRow(nc, "/V/clip.mp4", MediaType::Video);
        QVERIFY(ops.remove(row, CloudOps::DeleteScope::CloudOnly).ok);
        QVERIFY(!nc.exists("/V/clip.mp4"));
        QVERIFY(!nc.exists("/V/.thumb_clip.mp4.jpg"));
        QVERIFY(nc.exists("/V/keep.jpg"));
        QVERIFY(!repo.get(row.id).has_value());
    }
    void removeBothAndScopes()
    {
        for (int scope = 0; scope < 3; ++scope) {
            FakeNextcloud nc;
            nc.putFile("/P/s.jpg", jpegBytes());
            const QString local = work.filePath(QString("scope%1.jpg").arg(scope));
            QFile f(local);
            f.open(QIODevice::WriteOnly);
            f.write(jpegBytes());
            f.close();
            MediaRecord r;
            r.path = local;
            r.folder = work.path();
            r.name = "s.jpg";
            r.source = 2;
            r.remotePath = "/P/s.jpg";
            r.id = addRow(r);
            MediaRepository().updateCloud(r.id, 2, "/P/s.jpg", nc.etagOf("/P/s.jpg"), 0);
            auto dav = client(nc);
            MediaRepository repo;
            QStringList trashed;
            CloudOps ops(dav, repo, [&](const QString &path) {
                trashed << path;
                return QFile::remove(path);
            });
            const auto scopeValue = static_cast<CloudOps::DeleteScope>(scope);
            const MediaRecord row = *repo.get(r.id);
            QVERIFY2(ops.remove(row, scopeValue).ok, "scope");
            const auto after = repo.get(r.id);
            if (scopeValue == CloudOps::DeleteScope::LocalOnly) {
                QCOMPARE(trashed, QStringList{local});
                QVERIFY(nc.exists("/P/s.jpg"));
                QVERIFY(after);
                QCOMPARE(after->source, 1);
                QCOMPARE(after->path, QString("nextcloud:/P/s.jpg"));
            } else if (scopeValue == CloudOps::DeleteScope::CloudOnly) {
                QVERIFY(trashed.isEmpty());
                QVERIFY(!nc.exists("/P/s.jpg"));
                QVERIFY(QFile::exists(local));
                QVERIFY(after);
                QCOMPARE(after->source, 0);
                QVERIFY(after->remotePath.isEmpty());
                QCOMPARE(after->path, local);
            } else {
                QCOMPARE(trashed, QStringList{local});
                QVERIFY(!nc.exists("/P/s.jpg"));
                QVERIFY(!after.has_value());
            }
        }
    }
    void saveLocallyHandlesCollisionAndMtime()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpegBytes(), QDateTime::fromSecsSinceEpoch(kMtime, QTimeZone::utc()));
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        const MediaRecord row = cloudRow(nc, "/P/a.jpg");
        const QString dir = work.filePath("download");
        const auto a = ops.saveLocally(row, dir);
        const auto b = ops.saveLocally(row, dir);
        QVERIFY(a.ok && b.ok);
        QCOMPARE(a.path, dir + "/a.jpg");
        QCOMPARE(b.path, dir + "/a (2).jpg");
        QCOMPARE(QFileInfo(a.path).lastModified().toSecsSinceEpoch(), kMtime);
        QCOMPARE(QImage(a.path).size(), QSize(60, 40));
    }
    void offlineOperationsFail()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpegBytes());
        auto dav = client(nc);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        const MediaRecord row = cloudRow(nc, "/P/a.jpg");
        const QByteArray before = nc.file("/P/a.jpg");
        nc.setOffline(true);
        QFile f(work.filePath("e.jpg"));
        f.open(QIODevice::WriteOnly);
        f.write(jpegBytes());
        f.close();
        QVERIFY(!ops.rotate(row, true).ok);
        QVERIFY(!ops.replaceFromFile(row, f.fileName()).ok);
        QVERIFY(!ops.uploadCopy(row, f.fileName()).ok);
        QVERIFY(!ops.remove(row, CloudOps::DeleteScope::CloudOnly).ok);
        QVERIFY(!ops.saveLocally(row, work.filePath("dl2")).ok);
        nc.setOffline(false);
        QCOMPARE(nc.file("/P/a.jpg"), before);
        const auto kept = repo.get(row.id);
        QVERIFY(kept.has_value());
        QCOMPARE(kept->source, 1);
        QCOMPARE(kept->remoteEtag, row.remoteEtag);
        QVERIFY(!QDir(work.filePath("dl2")).exists() || QDir(work.filePath("dl2")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(tst_CloudOps)
#include "tst_cloudops.moc"
