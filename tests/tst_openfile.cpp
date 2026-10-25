#include <KLocalizedString>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtConcurrent>

#include "Database.h"
#include "MediaRepository.h"
#include "OpenFile.h"
#include "SingleInstance.h"

class tst_OpenFile : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    QString makeJpeg(const QString &rel)
    {
        const QString p = work.filePath(rel);
        QDir().mkpath(QFileInfo(p).absolutePath());
        QImage img(64, 32, QImage::Format_RGB32);
        img.fill(Qt::magenta);
        img.save(p, "JPEG");
        return p;
    }
    qint64 knownRow(const QString &path)
    {
        const QFileInfo fi(path);
        MediaRecord r;
        r.path = fi.absoluteFilePath();
        r.folder = fi.absolutePath();
        r.name = fi.fileName();
        r.size = fi.size();
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("o%1.db").arg(++counter)))); }

    void knownFileOpensInTheViewerAtItsPosition()
    {
        const QString p = makeJpeg("lib/a.jpg");
        const qint64 id = knownRow(p);
        const auto o = OpenFile::prepare(p);
        QVERIFY(o.error.isEmpty());
        QVERIFY(o.known);
        QCOMPARE(o.mediaId, id);
        QCOMPARE(o.folder, QFileInfo(p).absolutePath());
        QCOMPARE(MediaRepository().list(SortMode::Name, MediaFilter{}).size(), 1); // nothing was added
    }
    void unknownFileOpensAsSingleViewWithoutAGalleryEntry()
    {
        knownRow(makeJpeg("lib/a.jpg"));
        const QString outside = makeJpeg("elsewhere/b.jpg");
        const auto o = OpenFile::prepare(outside);
        QVERIFY(o.error.isEmpty());
        QVERIFY(!o.known);
        QVERIFY(o.mediaId > 0);
        // the picture is viewable through a filter on its id, but never shows up in the gallery, search, map or counts
        MediaFilter only;
        only.onlyId = o.mediaId;
        const auto rows = MediaRepository().list(SortMode::Name, only);
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].path, outside);
        QCOMPARE(rows[0].width, 64);
        QCOMPARE(MediaRepository().list(SortMode::Name, MediaFilter{}).size(), 1);
        QVERIFY(MediaRepository().geoRows(std::nullopt).isEmpty());
        // opening another file replaces the previous temporary entry; clearExternal removes it
        const QString other = makeJpeg("elsewhere/c.jpg");
        const auto o2 = OpenFile::prepare(other);
        QVERIFY(!MediaRepository().byFolderPrefix(QFileInfo(outside).absolutePath()).contains(outside)); // (the freed id may be reused)
        QVERIFY(MediaRepository().get(o2.mediaId).has_value());
        OpenFile::clearExternal();
        QVERIFY(MediaRepository().byFolderPrefix(QFileInfo(other).absolutePath()).isEmpty());
        // opening the same unknown file twice gives one entry
        const auto a = OpenFile::prepare(other);
        const auto b = OpenFile::prepare(other);
        QCOMPARE(a.mediaId, b.mediaId);
    }
    void aFileTheScannerFindsLaterBecomesAnOrdinaryPicture()
    {
        const QString p = makeJpeg("lib/new.jpg");
        const auto o = OpenFile::prepare(p);
        QVERIFY(!o.known);
        // the library scan reaches the file: it must show up in the gallery and survive the clean-up at quit
        MediaRecord r = *MediaRepository().get(o.mediaId);
        MediaRepository().upsert(r);
        QCOMPARE(MediaRepository().list(SortMode::Name, MediaFilter{}).size(), 1);
        OpenFile::clearExternal();
        QVERIFY(MediaRepository().get(o.mediaId).has_value());
    }
    void openingTheSameForeignFileAgainStillWorks()
    {
        const QString p = makeJpeg("elsewhere/again.jpg");
        const auto first = OpenFile::prepare(p);
        const auto second = OpenFile::prepare(p);
        QCOMPARE(second.mediaId, first.mediaId);
        QVERIFY(!second.known); // still a temporary single view, not "in the library"
        MediaFilter only;
        only.onlyId = second.mediaId;
        QCOMPARE(MediaRepository().list(SortMode::Name, only).size(), 1);
    }
    void temporaryRowsStayOutOfFolderListsAndLookups()
    {
        const QString p = makeJpeg("elsewhere/hidden.jpg");
        OpenFile::prepare(p);
        QVERIFY(MediaRepository().byFolderPrefix(QFileInfo(p).absolutePath()).isEmpty());
        QCOMPARE(MediaRepository().allFolders().size(), 0);
    }
    void socketLivesInTheRuntimeDirectory()
    {
        QTemporaryDir runtime;
        qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
        QVERIFY(SingleInstance::defaultName().startsWith(runtime.path()));
        qunsetenv("XDG_RUNTIME_DIR");
        QVERIFY(!SingleInstance::defaultName().isEmpty());
    }
    void relativeAndFileUrlArgumentsAreResolved()
    {
        const QString p = makeJpeg("rel/pic.jpg");
        makeJpeg("rel/sp ace.jpg");
        QFile txt(work.filePath("rel/notes.txt"));
        QVERIFY(txt.open(QIODevice::WriteOnly));
        txt.close();
        const QStringList args{"pic.jpg", "file://" + work.filePath("rel/sp%20ace.jpg"), "--analyze", "notes.txt", "missing.jpg", work.filePath("rel")};
        const QStringList out = OpenFile::resolveArguments(args, work.filePath("rel"));
        QCOMPARE(out, (QStringList{p, work.filePath("rel/sp ace.jpg")})); // options, text files, missing files and folders are dropped
    }
    void unsupportedFileGivesAMessage()
    {
        QFile f(work.filePath("x.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QVERIFY(!OpenFile::prepare(work.filePath("x.txt")).error.isEmpty());
        QVERIFY(!OpenFile::prepare(work.filePath("nope.jpg")).error.isEmpty());
        QFile empty(work.filePath("broken.jpg")); // a JPEG name with nothing in it still opens (the viewer shows its error)
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        QVERIFY(OpenFile::prepare(work.filePath("broken.jpg")).error.isEmpty());
    }
    void secondInstanceHandsTheFilesToTheRunningOne()
    {
        const QString name = QString("galgal-test-%1").arg(QCoreApplication::applicationPid());
        SingleInstance primary(name);
        QVERIFY(primary.listen());
        QSignalSpy got(&primary, &SingleInstance::filesReceived);
        // the "second process": a client that connects, sends and exits (here in a thread, the server needs our event loop)
        auto sent = QtConcurrent::run([name] { return SingleInstance::sendToRunning(name, {"/a/b.jpg", "/c d/e.png"}); });
        QVERIFY(got.wait(5000));
        QVERIFY(sent.result());
        QCOMPARE(got[0][0].toStringList(), (QStringList{"/a/b.jpg", "/c d/e.png"}));
        // nobody listening: the second instance becomes the primary itself
        QVERIFY(!SingleInstance::sendToRunning(name + "-nobody", {"/x.jpg"}));
    }
    void aSecondListenerDoesNotStealTheName()
    {
        const QString name = QString("galgal-test2-%1").arg(QCoreApplication::applicationPid());
        SingleInstance first(name);
        QVERIFY(first.listen());
        SingleInstance second(name);
        QVERIFY(!second.listen());
    }
};

QTEST_GUILESS_MAIN(tst_OpenFile)
#include "tst_openfile.moc"
