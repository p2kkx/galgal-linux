#include "Database.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <atomic>
#include <functional>

namespace {

using Migration = std::function<bool(QSqlDatabase &)>;

bool exec(QSqlDatabase &db, const QString &sql)
{
    QSqlQuery q(db);
    if (!q.exec(sql)) {
        qWarning("SQL failed: %s (%s)", qPrintable(sql), qPrintable(q.lastError().text()));
        return false;
    }
    return true;
}

bool migrateToV1(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("CREATE TABLE media ("
                       "id INTEGER PRIMARY KEY, path TEXT UNIQUE NOT NULL, folder TEXT NOT NULL, name TEXT NOT NULL,"
                       "size INTEGER, mtime_ms INTEGER, ctime_ms INTEGER, birth_ms INTEGER, exif_taken_ms INTEGER,"
                       "smart_ms INTEGER, width INTEGER, height INTEGER, orientation INTEGER DEFAULT 1,"
                       "media_type INTEGER, duration_ms INTEGER DEFAULT 0, favorite INTEGER DEFAULT 0,"
                       "latitude REAL, longitude REAL)"),
        QStringLiteral("CREATE INDEX idx_media_folder ON media(folder)"),
        QStringLiteral("CREATE INDEX idx_media_smart ON media(smart_ms)"),
        QStringLiteral("CREATE INDEX idx_media_exif ON media(exif_taken_ms)"),
        QStringLiteral("CREATE INDEX idx_media_birth ON media(birth_ms)"),
        QStringLiteral("CREATE INDEX idx_media_mtime ON media(mtime_ms)"),
        QStringLiteral("CREATE INDEX idx_media_name ON media(name COLLATE NOCASE)"),
        QStringLiteral("CREATE INDEX idx_media_favorite ON media(favorite)"),
        QStringLiteral("CREATE TABLE trash_records ("
                       "id INTEGER PRIMARY KEY, original_path TEXT NOT NULL, trash_url TEXT NOT NULL,"
                       "trashed_at_ms INTEGER NOT NULL, media_type INTEGER, name TEXT)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    return true;
}

const QList<Migration> &migrations()
{
    static const QList<Migration> list{migrateToV1};
    return list;
}

// Connection names must not be derived from QThread::currentThreadId(): glibc reuses ids of exited threads,
// and Qt refuses a cached connection that belongs to another (dead) thread.
struct ThreadConnections {
    QStringList names;
    int generation = -1;
    QString current;
    ~ThreadConnections()
    {
        for (const QString &n : std::as_const(names)) {
            QSqlDatabase::removeDatabase(n);
        }
    }
};
std::atomic_int s_nameCounter{0};

QMutex s_mutex;
QString s_path;
int s_generation = 0;

bool openConnection(QSqlDatabase &db)
{
    if (!db.open()) {
        qWarning("Cannot open database: %s", qPrintable(db.lastError().text()));
        return false;
    }
    return exec(db, QStringLiteral("PRAGMA journal_mode=WAL")) && exec(db, QStringLiteral("PRAGMA foreign_keys=ON"))
        && exec(db, QStringLiteral("PRAGMA busy_timeout=5000"));
}

int currentVersion(QSqlDatabase &db)
{
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT version FROM schema_version")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

}

bool Database::open(const QString &path)
{
    {
        QMutexLocker lock(&s_mutex);
        QDir().mkpath(QFileInfo(path).absolutePath());
        s_path = path;
        ++s_generation;
    }
    QSqlDatabase db = connection();
    if (!db.isOpen()) {
        return false;
    }
    if (!exec(db, QStringLiteral("CREATE TABLE IF NOT EXISTS schema_version (version INTEGER NOT NULL)"))) {
        return false;
    }
    int version = currentVersion(db);
    if (version == 0 && !exec(db, QStringLiteral("INSERT INTO schema_version(version) VALUES (0)"))) {
        return false;
    }
    for (; version < migrations().size(); ++version) {
        if (!db.transaction()) {
            return false;
        }
        if (!migrations()[version](db)
            || !exec(db, QStringLiteral("UPDATE schema_version SET version = %1").arg(version + 1))) {
            db.rollback();
            return false;
        }
        db.commit();
    }
    return true;
}

int Database::schemaVersion()
{
    QSqlDatabase db = connection();
    return currentVersion(db);
}

QSqlDatabase Database::connection()
{
    QString path;
    int generation;
    {
        QMutexLocker lock(&s_mutex);
        path = s_path;
        generation = s_generation;
    }
    thread_local ThreadConnections mine;
    if (mine.generation == generation && QSqlDatabase::contains(mine.current)) {
        return QSqlDatabase::database(mine.current);
    }
    const QString name = QStringLiteral("galgal-%1").arg(++s_nameCounter);
    mine.names.append(name);
    mine.current = name;
    mine.generation = generation;
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(path);
    openConnection(db);
    return db;
}
