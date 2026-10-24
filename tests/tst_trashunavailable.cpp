#include <QTest>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "Database.h"
#include "MediaRepository.h"
#include "TrashService.h"

// Separate executable: kio_trash workers cache the trash location, so the unusable $XDG_DATA_HOME
// must be in place before the first KIO job of the process.
class tst_TrashUnavailable : public QObject
{
    Q_OBJECT
    QTemporaryDir work{QDir::currentPath() + QStringLiteral("/trashtest-XXXXXX")};

private Q_SLOTS:
    void trashUnavailableAsksForPermanentDelete()
    {
        QVERIFY(work.isValid());
        const QString xdg = work.filePath("xdg-readonly");
        QDir().mkpath(xdg);
        QVERIFY(QFile::setPermissions(xdg, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        qputenv("XDG_DATA_HOME", xdg.toUtf8());

        const QString lib = work.filePath("lib");
        QDir().mkpath(lib);
        QVERIFY(Database::open(work.filePath("db.db")));
        QFile f(lib + "/a.jpg");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("data");
        f.close();
        MediaRecord r;
        r.path = f.fileName();
        r.folder = lib;
        r.name = "a.jpg";
        const qint64 id = MediaRepository().upsert(r);

        TrashService service(work.filePath("thumbs"));
        QSignalSpy ask(&service, &TrashService::needsPermanentDeleteConfirmation);
        service.trash({id});
        QVERIFY(ask.wait(15000));
        QCOMPARE(ask.first().first().value<QList<qint64>>(), QList<qint64>{id});
        QVERIFY(QFile::exists(f.fileName())); // nothing was deleted
        QVERIFY(MediaRepository().get(id).has_value());

        // after the user confirms
        QSignalSpy done(&service, &TrashService::finished);
        service.deleteFilesPermanently({id});
        QVERIFY(done.wait(5000));
        QVERIFY(!QFile::exists(f.fileName()));
        QVERIFY(!MediaRepository().get(id));
        QFile::setPermissions(xdg, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
};

QTEST_GUILESS_MAIN(tst_TrashUnavailable)
#include "tst_trashunavailable.moc"
