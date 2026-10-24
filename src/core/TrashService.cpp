#include "TrashService.h"

#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/ListJob>
#include <KIO/RestoreJob>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QSettings>
#include <QUrl>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QStandardPaths>
#include <QTimer>

#include "Database.h"
#include "MediaRepository.h"
#include "ThumbnailCache.h"

struct TrashService::Batch {
    int pending = 0;
    int ok = 0;
    int failed = 0;
    QList<qint64> unavailable;
    QSet<QString> foldersToScan;
};

namespace {

TrashRecord fromQuery(const QSqlQuery &q)
{
    TrashRecord r;
    r.id = q.value(0).toLongLong();
    r.originalPath = q.value(1).toString();
    r.trashUrl = q.value(2).toString();
    r.trashedAtMs = q.value(3).toLongLong();
    r.type = static_cast<MediaType>(q.value(4).toInt());
    r.name = q.value(5).toString();
    return r;
}

const QString kSelect = QStringLiteral("SELECT id, original_path, trash_url, trashed_at_ms, media_type, name FROM trash_records");

void removeRecord(qint64 id)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM trash_records WHERE id = ?"));
    q.addBindValue(id);
    q.exec();
}

}

TrashService::TrashService(const QString &thumbDir, QObject *parent)
    : QObject(parent)
    , m_thumbDir(thumbDir)
{
}

QList<TrashRecord> TrashService::records() const
{
    QList<TrashRecord> out;
    QSqlQuery q(Database::connection());
    q.exec(kSelect + QStringLiteral(" ORDER BY trashed_at_ms DESC, id DESC"));
    while (q.next()) {
        out.append(fromQuery(q));
    }
    return out;
}

std::optional<TrashRecord> TrashService::record(qint64 id) const
{
    QSqlQuery q(Database::connection());
    q.prepare(kSelect + QStringLiteral(" WHERE id = ?"));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

QString TrashService::thumbnailPath(qint64 id) const
{
    return m_thumbDir + QStringLiteral("/trash/%1.jpg").arg(id);
}

QString TrashService::trashedFilePath(const QString &trashUrl)
{
    // kio_trash names entries "<trashId>-<name>"; id 0 is the home trash.
    const QString name = QUrl(trashUrl).path().mid(1);
    if (!name.startsWith(QLatin1String("0-"))) {
        return {};
    }
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/files/") + name.mid(2);
    return QFileInfo::exists(path) ? path : QString();
}

TrashService::Match TrashService::verify(const TrashRecord &r)
{
    const QString name = QUrl(r.trashUrl).path().mid(1);
    if (!name.startsWith(QLatin1String("0-"))) {
        return Match::Unknown; // other partitions' trash: cannot check, trust the name
    }
    const QString info = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/info/")
        + name.mid(2) + QStringLiteral(".trashinfo");
    QFile f(info);
    if (!f.open(QIODevice::ReadOnly)) {
        return Match::No;
    }
    QString path;
    QDateTime date;
    for (const QByteArray &line : f.readAll().split('\n')) {
        if (line.startsWith("Path=")) {
            path = QUrl::fromPercentEncoding(line.mid(5).trimmed());
        } else if (line.startsWith("DeletionDate=")) {
            date = QDateTime::fromString(QString::fromUtf8(line.mid(13).trimmed()), Qt::ISODate);
        }
    }
    const bool sameDate = date.isValid() && qAbs(date.toMSecsSinceEpoch() - r.trashedAtMs) < 120000;
    return path == r.originalPath && sameDate ? Match::Yes : Match::No;
}

void TrashService::finish(const std::shared_ptr<Batch> &batch)
{
    Q_EMIT recordsChanged();
    Q_EMIT finished(batch->ok, batch->failed);
    if (!batch->unavailable.isEmpty()) {
        Q_EMIT needsPermanentDeleteConfirmation(batch->unavailable);
    }
}

void TrashService::trash(const QList<qint64> &mediaIds)
{
    auto batch = std::make_shared<Batch>();
    batch->pending = mediaIds.size() + 1; // +1 guards against finishing while still queueing
    ThumbnailCache cache(m_thumbDir);
    MediaRepository repo;
    const auto done = [this, batch] {
        if (--batch->pending == 0) {
            finish(batch);
        }
    };
    for (const qint64 id : mediaIds) {
        const auto rec = repo.get(id);
        if (!rec || !QFileInfo::exists(rec->path)) {
            ++batch->failed;
            --batch->pending;
            continue;
        }
        auto target = std::make_shared<QUrl>();
        KIO::CopyJob *job = KIO::trash(QUrl::fromLocalFile(rec->path), KIO::HideProgressInfo);
        connect(job, &KIO::CopyJob::copyingDone, this, [target](KIO::Job *, const QUrl &, const QUrl &to, const QDateTime &, bool, bool) { *target = to; });
        connect(job, &KJob::result, this, [this, batch, done, target, rec = *rec, cache](KJob *j) mutable {
            if (j->error() == 0 && target->isValid()) {
                QSqlQuery q(Database::connection());
                q.prepare(QStringLiteral("INSERT INTO trash_records (original_path, trash_url, trashed_at_ms, media_type, name) VALUES (?,?,?,?,?)"));
                q.addBindValue(rec.path);
                q.addBindValue(target->toString());
                q.addBindValue(QDateTime::currentMSecsSinceEpoch());
                q.addBindValue(static_cast<int>(rec.type));
                q.addBindValue(rec.name);
                if (q.exec()) {
                    const qint64 recordId = q.lastInsertId().toLongLong();
                    QDir().mkpath(m_thumbDir + QStringLiteral("/trash"));
                    if (QFile::exists(cache.cachedPath(rec))) { // only an existing thumbnail; never decode on the UI thread
                        QFile::copy(cache.cachedPath(rec), thumbnailPath(recordId));
                    }
                }
                MediaRepository().removeByPaths({rec.path});
                ++batch->ok;
            } else if (j->error() == KIO::ERR_DOES_NOT_EXIST || j->error() == KIO::ERR_USER_CANCELED) {
                ++batch->failed;
            } else {
                batch->unavailable.append(rec.id);
            }
            done();
        });
    }
    QTimer::singleShot(0, this, done);
}

void TrashService::restore(const QList<qint64> &recordIds)
{
    auto batch = std::make_shared<Batch>();
    batch->pending = recordIds.size() + 1;
    const auto done = [this, batch] {
        if (--batch->pending == 0) {
            const QStringList folders(batch->foldersToScan.cbegin(), batch->foldersToScan.cend());
            const ScanOptions options = m_options;
            auto *watcher = new QFutureWatcher<void>(this);
            connect(watcher, &QFutureWatcher<void>::finished, this, [this, batch, watcher] {
                watcher->deleteLater();
                finish(batch);
            });
            watcher->setFuture(QtConcurrent::run([folders, options] {
                LibraryScanner scanner;
                for (const QString &folder : folders) {
                    scanner.scanFolder(folder, options);
                }
            }));
        }
    };
    for (const qint64 id : recordIds) {
        const auto rec = record(id);
        if (!rec) {
            ++batch->failed;
            --batch->pending;
            continue;
        }
        if (verify(*rec) == Match::No) { // the entry is gone or now belongs to another file
            removeRecord(rec->id);
            QFile::remove(thumbnailPath(rec->id));
            ++batch->failed;
            --batch->pending;
            continue;
        }
        KIO::RestoreJob *job = KIO::restoreFromTrash({QUrl(rec->trashUrl)}, KIO::HideProgressInfo);
        connect(job, &KJob::result, this, [this, batch, done, rec = *rec](KJob *j) {
            if (j->error() == 0) {
                removeRecord(rec.id);
                QFile::remove(thumbnailPath(rec.id));
                batch->foldersToScan.insert(QFileInfo(rec.originalPath).absolutePath());
                ++batch->ok;
            } else {
                ++batch->failed;
            }
            done();
        });
    }
    QTimer::singleShot(0, this, done);
}

void TrashService::deletePermanently(const QList<qint64> &recordIds)
{
    auto batch = std::make_shared<Batch>();
    batch->pending = recordIds.size() + 1;
    const auto done = [this, batch] {
        if (--batch->pending == 0) {
            finish(batch);
        }
    };
    for (const qint64 id : recordIds) {
        const auto rec = record(id);
        if (!rec) {
            ++batch->failed;
            --batch->pending;
            continue;
        }
        if (verify(*rec) == Match::No) { // never delete an entry that is no longer ours
            removeRecord(rec->id);
            QFile::remove(thumbnailPath(rec->id));
            ++batch->ok;
            --batch->pending;
            continue;
        }
        KIO::DeleteJob *job = KIO::del(QUrl(rec->trashUrl), KIO::HideProgressInfo);
        connect(job, &KJob::result, this, [this, batch, done, rec = *rec](KJob *j) {
            // an entry that is already gone counts as deleted
            if (j->error() == 0 || j->error() == KIO::ERR_DOES_NOT_EXIST) {
                removeRecord(rec.id);
                QFile::remove(thumbnailPath(rec.id));
                ++batch->ok;
            } else {
                ++batch->failed;
            }
            done();
        });
    }
    QTimer::singleShot(0, this, done);
}

void TrashService::emptyAll()
{
    QList<qint64> ids;
    for (const TrashRecord &r : records()) {
        ids.append(r.id);
    }
    deletePermanently(ids);
}

void TrashService::deleteFilesPermanently(const QList<qint64> &mediaIds)
{
    auto batch = std::make_shared<Batch>();
    MediaRepository repo;
    for (const qint64 id : mediaIds) {
        const auto rec = repo.get(id);
        if (rec && QFile::remove(rec->path)) {
            repo.removeByPaths({rec->path});
            ++batch->ok;
        } else {
            ++batch->failed;
        }
    }
    QTimer::singleShot(0, this, [this, batch] { finish(batch); });
}

void TrashService::reconcile()
{
    auto names = std::make_shared<QSet<QString>>();
    KIO::ListJob *job = KIO::listDir(QUrl(QStringLiteral("trash:/")), KIO::HideProgressInfo);
    connect(job, &KIO::ListJob::entries, this, [names](KIO::Job *, const KIO::UDSEntryList &list) {
        for (const KIO::UDSEntry &e : list) {
            names->insert(e.stringValue(KIO::UDSEntry::UDS_NAME));
        }
    });
    connect(job, &KJob::result, this, [this, names](KJob *j) {
        if (j->error() == 0) {
            for (const TrashRecord &r : records()) {
                if (!names->contains(QUrl(r.trashUrl).path().mid(1)) || verify(r) == Match::No) {
                    removeRecord(r.id);
                    QFile::remove(thumbnailPath(r.id));
                }
            }
            Q_EMIT recordsChanged();
        }
        Q_EMIT reconciled();
    });
}
