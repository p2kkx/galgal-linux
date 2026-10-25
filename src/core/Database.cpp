#include "Database.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <atomic>
#include <algorithm>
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

bool migrateToV2(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("CREATE TABLE tags (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE, color TEXT)"),
        QStringLiteral("CREATE TABLE media_tags ("
                       "media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE,"
                       "tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,"
                       "source INTEGER NOT NULL, confidence REAL, app_version TEXT,"
                       "PRIMARY KEY(media_id, tag_id))"),
        QStringLiteral("CREATE INDEX idx_media_tags_tag ON media_tags(tag_id)"),
        QStringLiteral("CREATE TABLE media_people ("
                       "media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE,"
                       "name TEXT NOT NULL, PRIMARY KEY(media_id, name))"),
        QStringLiteral("CREATE TABLE write_queue ("
                       "id INTEGER PRIMARY KEY, media_path TEXT NOT NULL UNIQUE, attempts INTEGER NOT NULL DEFAULT 0,"
                       "last_error TEXT, created_ms INTEGER NOT NULL, next_try_ms INTEGER NOT NULL DEFAULT 0)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    // ctime differs from the stored one → every file is read once more, so tags already present in XMP get indexed
    return exec(db, QStringLiteral("UPDATE media SET ctime_ms = 0"));
}

// generation: bumped by every enqueue so the worker can tell whether a request arrived while it was writing
bool migrateToV3(QSqlDatabase &db)
{
    return exec(db, QStringLiteral("ALTER TABLE write_queue ADD COLUMN generation INTEGER NOT NULL DEFAULT 0"));
}

// Cloud rows (Nextcloud): source 0 = local, 1 = only in the cloud, 2 = local and cloud
bool migrateToV4(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("ALTER TABLE media ADD COLUMN source INTEGER NOT NULL DEFAULT 0"),
        QStringLiteral("ALTER TABLE media ADD COLUMN remote_path TEXT"),
        QStringLiteral("ALTER TABLE media ADD COLUMN remote_etag TEXT"),
        QStringLiteral("ALTER TABLE media ADD COLUMN missing_listings INTEGER NOT NULL DEFAULT 0"),
        QStringLiteral("CREATE INDEX idx_media_remote ON media(remote_path)"),
        QStringLiteral("CREATE TABLE online_folders (path TEXT PRIMARY KEY, ml_enabled INTEGER NOT NULL DEFAULT 0,"
                       "last_listed_ms INTEGER NOT NULL DEFAULT 0)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    return true;
}

// Albums (linked pictures, never copies). key: remote path for cloud pictures, "local:<device>:<name>|<size>" otherwise.
bool migrateToV5(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("CREATE TABLE albums (id INTEGER PRIMARY KEY, uuid TEXT NOT NULL UNIQUE, name TEXT NOT NULL,"
                       "created_ms INTEGER NOT NULL, modified_ms INTEGER NOT NULL, etag TEXT, remote_file TEXT, deleted_ms INTEGER,"
                       "dirty INTEGER NOT NULL DEFAULT 1)"),
        QStringLiteral("CREATE TABLE album_items ("
                       "album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE, key TEXT NOT NULL,"
                       "media_id INTEGER REFERENCES media(id) ON DELETE SET NULL, rel_path TEXT, name TEXT NOT NULL, size INTEGER,"
                       "taken_at TEXT, added_ms INTEGER NOT NULL, local_only_device TEXT, PRIMARY KEY(album_id, key))"),
        QStringLiteral("CREATE INDEX idx_album_items_media ON album_items(media_id)"),
        QStringLiteral("CREATE TABLE album_removed ("
                       "album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE, key TEXT NOT NULL, removed_ms INTEGER NOT NULL,"
                       "PRIMARY KEY(album_id, key))"),
        QStringLiteral("CREATE TABLE app_state (key TEXT PRIMARY KEY, value TEXT)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    return true;
}

// Analysis: faces and persons, per-step state, OCR text, log. Face coordinates are fractions of the upright picture.
bool migrateToV6(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("CREATE TABLE persons (id INTEGER PRIMARY KEY, name TEXT, thumbnail_face_id INTEGER, created_ms INTEGER NOT NULL,"
                       "embedding BLOB, embedding_version TEXT)"),
        QStringLiteral("CREATE TABLE faces ("
                       "id INTEGER PRIMARY KEY, media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE,"
                       "person_id INTEGER REFERENCES persons(id) ON DELETE SET NULL, x REAL, y REAL, w REAL, h REAL,"
                       "confidence REAL, embedding BLOB, embedding_version TEXT)"),
        QStringLiteral("CREATE INDEX idx_faces_media ON faces(media_id)"),
        QStringLiteral("CREATE INDEX idx_faces_person ON faces(person_id)"),
        QStringLiteral("CREATE TABLE analysis_state ("
                       "media_id INTEGER PRIMARY KEY REFERENCES media(id) ON DELETE CASCADE, faces_ms INTEGER, classify_ms INTEGER,"
                       "ocr_ms INTEGER, gps_ms INTEGER, mtime_ms INTEGER)"),
        QStringLiteral("CREATE TABLE media_ocr (media_id INTEGER PRIMARY KEY REFERENCES media(id) ON DELETE CASCADE, text TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE analysis_log (id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, message TEXT NOT NULL, media_id INTEGER)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    return true;
}

// Full text search over names, tags, people and recognised text. Kept up to date by SearchIndex, not by triggers.
bool migrateToV7(QSqlDatabase &db)
{
    return exec(db,
                QStringLiteral("CREATE VIRTUAL TABLE search_fts USING fts5(media_id UNINDEXED, name, tags, people, ocr,"
                               " tokenize='unicode61 remove_diacritics 2')"));
}

// Perceptual hash of photos for the duplicate finder; phash_stamp = analysisStamp of the file the hash was made from
bool migrateToV8(QSqlDatabase &db)
{
    return exec(db, QStringLiteral("ALTER TABLE media ADD COLUMN phash INTEGER")) && exec(db, QStringLiteral("ALTER TABLE media ADD COLUMN phash_stamp INTEGER"));
}

// Backup: local folder -> Nextcloud folder pairs, what was uploaded, content hashes, log
bool migrateToV9(QSqlDatabase &db)
{
    const QStringList statements{
        QStringLiteral("CREATE TABLE backup_pairs (id INTEGER PRIMARY KEY, local_path TEXT NOT NULL, remote_path TEXT NOT NULL,"
                       " include_sub INTEGER NOT NULL DEFAULT 1, unmetered_only INTEGER NOT NULL DEFAULT 1, skip_hidden INTEGER NOT NULL DEFAULT 1,"
                       " excluded_ext TEXT NOT NULL DEFAULT '', last_sync_ms INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE backup_files (pair_id INTEGER NOT NULL REFERENCES backup_pairs(id) ON DELETE CASCADE, rel_path TEXT NOT NULL,"
                       " mtime_ms INTEGER NOT NULL, size INTEGER NOT NULL, remote_path TEXT NOT NULL, PRIMARY KEY(pair_id, rel_path))"),
        QStringLiteral("CREATE TABLE backup_uploads (hash TEXT PRIMARY KEY, remote_path TEXT NOT NULL, uploaded_ms INTEGER NOT NULL)"),
        QStringLiteral("CREATE TABLE backup_log (id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, pair_id INTEGER, file TEXT NOT NULL,"
                       " remote_path TEXT, ok INTEGER NOT NULL, message TEXT)"),
    };
    for (const auto &s : statements) {
        if (!exec(db, s)) {
            return false;
        }
    }
    return true;
}

// Pictures opened from outside the library ("Open with galgal"): temporary rows, never listed
bool migrateToV10(QSqlDatabase &db)
{
    return exec(db, QStringLiteral("ALTER TABLE media ADD COLUMN external INTEGER NOT NULL DEFAULT 0"));
}

const QList<Migration> &migrations()
{
    static const QList<Migration> list{migrateToV1, migrateToV2, migrateToV3, migrateToV4, migrateToV5, migrateToV6, migrateToV7, migrateToV8, migrateToV9, migrateToV10};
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

bool Database::open(const QString &path, int maxVersion)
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
    const int target = maxVersion < 0 ? int(migrations().size()) : std::min(maxVersion, int(migrations().size()));
    for (; version < target; ++version) {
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
