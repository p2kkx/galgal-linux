#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "FolderRepository.h"
#include "FolderListModel.h"
#include "FolderTreeModel.h"
#include "LibraryScanner.h"
#include "MediaRepository.h"
#include "TagRepository.h"

class tst_Folders : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 add(const QString &path, qint64 smart = 1)
    {
        MediaRecord r;
        r.path = path;
        r.folder = QFileInfo(path).path();
        r.name = QFileInfo(path).fileName();
        r.smartMs = r.mtimeMs = smart;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static QStringList names(const QList<FolderInfo> &folders)
    {
        QStringList out;
        for (const auto &f : folders) {
            out << f.name;
        }
        return out;
    }
    static QModelIndex find(const QAbstractItemModel &m, const QString &path, const QModelIndex &parent = {})
    {
        for (int i = 0; i < m.rowCount(parent); ++i) {
            const QModelIndex idx = m.index(i, 0, parent);
            const QString p = idx.data(FolderTreeModel::PathRole).toString();
            if (p == path) {
                return idx;
            }
            if (path.startsWith(p + "/")) {
                return find(m, path, idx);
            }
        }
        return {};
    }
    static QString makeJpeg(const QString &path)
    {
        QDir().mkpath(QFileInfo(path).path());
        QImage img(8, 8, QImage::Format_RGB32);
        img.fill(Qt::blue);
        Q_ASSERT(img.save(path));
        return QFileInfo(path).canonicalFilePath();
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("f%1.db").arg(++counter)))); }

    void foldersCountCoverAndSort()
    {
        add("/lib/Zebra/z1.jpg", 5);
        const qint64 newest = add("/lib/anna/a2.jpg", 20);
        add("/lib/anna/a1.jpg", 10);
        add("/lib/Bernd/b1.jpg", 7);
        add("/lib/Ärger mit Leerzeichen/x.jpg", 1);
        add("/lib/anna/sub/s.jpg", 99); // other folder: not counted in anna's direct count
        const auto folders = FolderRepository().folders();
        QCOMPARE(folders.size(), 5);
        QCOMPARE(folders[0].name, QString("anna")); // before "Bernd": sorting ignores case
        QCOMPARE(folders[0].count, 2);
        QCOMPARE(folders[0].coverMediaId, newest);
        QCOMPARE(folders[0].path, QString("/lib/anna"));
        QVERIFY(names(folders).contains("Ärger mit Leerzeichen"));
        QVERIFY(names(folders).indexOf("Bernd") < names(folders).indexOf("Zebra"));
        MediaFilter f;
        f.excludedFolders = {"/lib/anna"};
        QVERIFY(!names(FolderRepository().folders(f)).contains("anna"));
        QVERIFY(!names(FolderRepository().folders(f)).contains("sub")); // below the excluded folder
        QCOMPARE(FolderRepository().countRecursive("/lib/anna"), 3);
    }
    void treeCountsAreRecursiveAndCheckStateIsPartial()
    {
        add("/lib/a/1.jpg");
        add("/lib/a/2.jpg");
        add("/lib/a/sub/3.jpg");
        add("/lib/b/4.jpg");
        FolderTreeModel m;
        m.setRoots({"/lib"});
        QCOMPARE(m.rowCount(), 1);
        const QModelIndex lib = find(m, "/lib");
        QVERIFY(lib.isValid());
        QVERIFY(lib.data(FolderTreeModel::IsRootRole).toBool());
        QCOMPARE(lib.data(FolderTreeModel::CountRole).toInt(), 4);
        QCOMPARE(find(m, "/lib/a").data(FolderTreeModel::CountRole).toInt(), 3);
        QCOMPARE(find(m, "/lib/a").data(FolderTreeModel::NameRole).toString(), QString("a"));
        QCOMPARE(m.rowCount(find(m, "/lib")), 2);
        QSignalSpy changed(&m, &FolderTreeModel::excludedFoldersChanged);
        m.setExcluded(find(m, "/lib/a/sub"), true);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(m.excludedFolders(), QStringList{"/lib/a/sub"});
        QCOMPARE(find(m, "/lib/a/sub").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::Unchecked));
        QCOMPARE(find(m, "/lib/a").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::PartiallyChecked));
        QCOMPARE(find(m, "/lib").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::PartiallyChecked));
        QCOMPARE(find(m, "/lib/b").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::Checked));
        m.setExcluded(find(m, "/lib/a/sub"), false);
        QVERIFY(m.excludedFolders().isEmpty());
        QCOMPARE(find(m, "/lib").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::Checked));
    }
    void nestedExclusionStoresTopmostOnly()
    {
        add("/lib/a/1.jpg");
        add("/lib/a/sub/2.jpg");
        add("/lib/a/sub/deep/3.jpg");
        add("/lib/a/other/4.jpg");
        FolderTreeModel m;
        m.setRoots({"/lib"});
        m.setExcluded(find(m, "/lib/a/sub/deep"), true);
        m.setExcluded(find(m, "/lib/a/sub"), true);
        QCOMPARE(m.excludedFolders(), QStringList{"/lib/a/sub"});
        m.setExcluded(find(m, "/lib/a"), true);
        QCOMPARE(m.excludedFolders(), QStringList{"/lib/a"});
        m.setExcluded(find(m, "/lib/a/other"), true); // already hidden through its parent
        QCOMPARE(m.excludedFolders(), QStringList{"/lib/a"});
        QCOMPARE(find(m, "/lib/a/sub/deep").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::Unchecked));
        // a child of an excluded folder cannot be included on its own: files directly in the parent would reappear
        // and folders that do not exist yet would show up
        m.setExcluded(find(m, "/lib/a/other"), false);
        QCOMPARE(m.excludedFolders(), QStringList{"/lib/a"});
        QVERIFY(find(m, "/lib/a/other").data(FolderTreeModel::LockedRole).toBool());
        QVERIFY(!find(m, "/lib/a").data(FolderTreeModel::LockedRole).toBool());
        QVERIFY(!find(m, "/lib").data(FolderTreeModel::LockedRole).toBool());
        // the excluded folder itself can be included again, which frees everything below
        m.setExcluded(find(m, "/lib/a"), false);
        QVERIFY(m.excludedFolders().isEmpty());
        QCOMPARE(find(m, "/lib/a/other").data(FolderTreeModel::CheckStateRole).toInt(), int(Qt::Checked));
    }
    void exclusionHidesButKeepsRows()
    {
        const QString lib = QFileInfo(makeJpeg(work.filePath("lib/ok/b.jpg"))).path() + "/..";
        const QString root = QDir(lib).canonicalPath();
        const QString priv = makeJpeg(work.filePath("lib/privat/a.jpg"));
        ScanOptions options;
        options.roots = {root};
        LibraryScanner().scan(options);
        MediaRepository repo;
        const qint64 id = repo.byFolderPrefix(root).value(priv).id;
        QVERIFY(id > 0);
        repo.setFavorite(id, true);
        TagRepository().addManual({id}, "Geheim");
        // exclude: not visible any more, rows and their data stay
        options.excludedFolders = {root + "/privat"};
        LibraryScanner().scan(options);
        MediaFilter f;
        f.excludedFolders = options.excludedFolders;
        QCOMPARE(repo.list(SortMode::Name, f).size(), 1);
        QCOMPARE(repo.list(SortMode::Name, f)[0].name, QString("b.jpg"));
        f.favoritesOnly = true;
        QVERIFY(repo.list(SortMode::Name, f).isEmpty());
        QVERIFY(!names(FolderRepository().folders(f)).contains("privat"));
        QVERIFY(repo.get(id).has_value());
        QCOMPARE(TagRepository().tagsOf(id).size(), 1);
        QVERIFY(repo.get(id)->favorite);
        // include again: favourite and tag are back
        options.excludedFolders.clear();
        LibraryScanner().scan(options);
        MediaFilter g;
        g.favoritesOnly = true;
        g.tag = "Geheim";
        QCOMPARE(repo.list(SortMode::Name, g).size(), 1);
    }
    void specialCharactersInPaths()
    {
        const QString odd = "/lib/Kinder & Urlaub 100%";
        add(odd + "/Ärger/1.jpg");
        add(odd + "/2.jpg");
        add(odd + "_x/3.jpg"); // sibling that shares the prefix
        add("/lib/Kinder & Urlaub 100/4.jpg");
        add("/lib/Kinder & Urlaub 1000/5.jpg");
        MediaRepository repo;
        MediaFilter f;
        f.folder = odd;
        QCOMPARE(repo.list(SortMode::Name, f).size(), 2);
        f.folder = odd + "/Ärger";
        QCOMPARE(repo.list(SortMode::Name, f).size(), 1);
        MediaFilter ex;
        ex.excludedFolders = {odd};
        QCOMPARE(repo.list(SortMode::Name, ex).size(), 3);
        QCOMPARE(FolderRepository().countRecursive(odd), 2);
    }
    void watcherIgnoresExcluded()
    {
        const QString file = makeJpeg(work.filePath("lib2/privat/a.jpg"));
        const QString root = QFileInfo(file).path() + "/..";
        const QString canonicalRoot = QDir(root).canonicalPath();
        ScanOptions options;
        options.roots = {canonicalRoot};
        options.excludedFolders = {canonicalRoot + "/privat"};
        const ScanResult r = LibraryScanner().scanFolder(canonicalRoot + "/privat", options);
        QCOMPARE(r.added + r.updated + r.removed, 0);
        QVERIFY(MediaRepository().list(SortMode::Name, false).isEmpty());
    }
    void folderListModelExposesFolders()
    {
        const qint64 cover = add("/lib/b/2.jpg", 9);
        add("/lib/b/1.jpg", 1);
        add("/lib/a/3.jpg", 3);
        FolderListModel m;
        m.reload();
        QCOMPARE(m.rowCount(), 2);
        QCOMPARE(m.data(m.index(0), FolderListModel::NameRole).toString(), QString("a"));
        QCOMPARE(m.data(m.index(1), FolderListModel::PathRole).toString(), QString("/lib/b"));
        QCOMPARE(m.data(m.index(1), FolderListModel::CountRole).toInt(), 2);
        QCOMPARE(m.data(m.index(1), FolderListModel::CoverRole).toLongLong(), cover);
        m.setExcludedFolders({"/lib/a"});
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.data(m.index(0), FolderListModel::NameRole).toString(), QString("b"));
    }
    void cameraFolderGuess()
    {
        add("/pics/holiday/1.jpg");
        QVERIFY(FolderRepository().guessCameraFolder().isEmpty());
        add("/pics/Camera/1.jpg");
        add("/pics/DCIM/Camera/1.jpg");
        add("/pics/DCIM/Camera/2.jpg");
        QCOMPARE(FolderRepository().guessCameraFolder(), QString("/pics/DCIM/Camera")); // most photos wins
    }
};

QTEST_GUILESS_MAIN(tst_Folders)
#include "tst_folders.moc"
