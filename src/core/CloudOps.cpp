#include "CloudOps.h"

#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimeZone>

#include "Database.h"
#include "FileTimes.h"
#include "MediaDates.h"
#include "Rotation.h"

namespace {

QString parentOf(const QString &remote)
{
    return remote.left(remote.lastIndexOf(QLatin1Char('/')));
}

QString sidecarFor(const QString &remote)
{
    const int slash = remote.lastIndexOf(QLatin1Char('/'));
    return remote.left(slash + 1) + QStringLiteral(".thumb_") + remote.mid(slash + 1) + QStringLiteral(".jpg");
}

QDateTime mtimeOf(const MediaRecord &r)
{
    return QDateTime::fromMSecsSinceEpoch(r.mtimeMs, QTimeZone::utc());
}

}

CloudOps::CloudOps(WebDavClient &dav, MediaRepository &repo, std::function<bool(const QString &)> trashLocal)
    : m_dav(dav)
    , m_repo(repo)
    , m_trashLocal(std::move(trashLocal))
{
}

CloudOps::OpResult CloudOps::fail(const DavResult &r, const QString &fallback) const
{
    if (r.status == 412) {
        return {false, i18n("The file was changed on the server in the meantime. Nothing was changed."), {}};
    }
    return {false, r.error.isEmpty() ? fallback : r.error, {}};
}

CloudOps::OpResult CloudOps::rotate(const MediaRecord &row, bool clockwise)
{
    if (row.source == 2) {
        int orientation = 1;
        if (::rotate(row.path, clockwise, &orientation) != RotateResult::Ok) {
            return {false, i18n("The picture could not be turned."), {}};
        }
        m_repo.updateOrientation(row.id, orientation);
        return {true, {}, {}};
    }
    if (row.source != 1) {
        return {false, i18n("This picture is not in the cloud."), {}};
    }
    const DavResult down = m_dav.get(row.remotePath);
    if (!down.ok()) {
        return fail(down, i18n("The picture could not be downloaded."));
    }
    QTemporaryDir tmp;
    const QString file = tmp.filePath(row.name);
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(down.body) != down.body.size()) {
        return {false, i18n("The picture could not be saved temporarily."), {}};
    }
    f.close();
    int orientation = 1;
    if (::rotate(file, clockwise, &orientation) != RotateResult::Ok) {
        return {false, i18n("This format cannot be turned without loss."), {}};
    }
    QFile turned(file);
    turned.open(QIODevice::ReadOnly);
    const QByteArray bytes = turned.readAll();
    const DavResult up = m_dav.put(row.remotePath, bytes, mtimeOf(row), row.remoteEtag);
    if (!up.ok()) {
        return fail(up, i18n("The picture could not be uploaded."));
    }
    m_repo.updateCloud(row.id, 1, row.remotePath, up.etag, 0);
    if (auto updated = m_repo.get(row.id)) {
        updated->size = bytes.size();
        m_repo.upsert(*updated);
    }
    m_repo.updateOrientation(row.id, orientation); // the viewer shows the turn at once
    return {true, {}, {}};
}

CloudOps::OpResult CloudOps::replaceFromFile(const MediaRecord &row, const QString &editedLocalFile)
{
    QFile f(editedLocalFile);
    if (!f.open(QIODevice::ReadOnly)) {
        return {false, i18n("The edited picture cannot be read."), {}};
    }
    const QByteArray bytes = f.readAll();
    const DavResult up = m_dav.put(row.remotePath, bytes, mtimeOf(row), row.remoteEtag);
    if (!up.ok()) {
        return fail(up, i18n("The picture could not be uploaded."));
    }
    m_repo.updateCloud(row.id, row.source, row.remotePath, up.etag, 0);
    MediaRecord updated = *m_repo.get(row.id);
    updated.size = bytes.size();
    m_repo.upsert(updated);
    return {true, {}, row.remotePath};
}

CloudOps::OpResult CloudOps::uploadCopy(const MediaRecord &row, const QString &editedLocalFile)
{
    QFile f(editedLocalFile);
    if (!f.open(QIODevice::ReadOnly)) {
        return {false, i18n("The edited picture cannot be read."), {}};
    }
    const QByteArray bytes = f.readAll();
    const QFileInfo name(row.remotePath);
    const QString dir = parentOf(row.remotePath);
    for (int n = 1; n < 1000; ++n) {
        const QString target = dir + QLatin1Char('/') + name.completeBaseName() + QStringLiteral("_edit") + (n > 1 ? QString::number(n) : QString())
            + QLatin1Char('.') + name.suffix();
        const DavResult up = m_dav.put(target, bytes, QDateTime::currentDateTimeUtc(), {}, true);
        if (up.status == 412) {
            continue; // the name is taken
        }
        if (!up.ok()) {
            return fail(up, i18n("The copy could not be uploaded."));
        }
        MediaRecord copy = row;
        copy.id = 0;
        copy.path = QStringLiteral("nextcloud:") + target;
        copy.folder = QStringLiteral("nextcloud:") + dir;
        copy.name = target.mid(target.lastIndexOf(QLatin1Char('/')) + 1);
        copy.size = bytes.size();
        copy.mtimeMs = QDateTime::currentMSecsSinceEpoch();
        copy.ctimeMs = copy.birthMs = copy.mtimeMs;
        copy.smartMs = MediaDates::smart(std::nullopt, copy.name, copy.mtimeMs);
        copy.favorite = false;
        copy.source = 0;
        copy.remotePath.clear();
        copy.remoteEtag.clear();
        const qint64 id = m_repo.upsert(copy);
        m_repo.updateCloud(id, 1, target, up.etag, 0);
        return {true, {}, target};
    }
    return {false, i18n("No free name for the copy."), {}};
}

CloudOps::OpResult CloudOps::remove(const MediaRecord &row, DeleteScope scope)
{
    // The scope was chosen for a whole selection; every row gets what fits it: a plain local picture is deleted
    // locally whatever was chosen, a local + cloud picture without a cloud path counts as local, a cloud-only picture has
    // nothing local to do.
    if (row.source == 0 || row.remotePath.isEmpty()) {
        scope = DeleteScope::Both;
    }
    if (row.source == 1 && scope == DeleteScope::LocalOnly) {
        return {true, {}, {}};
    }
    const bool cloudPart = scope != DeleteScope::LocalOnly && row.source != 0;
    const bool localPart = scope != DeleteScope::CloudOnly && row.source != 1;
    if (cloudPart) {
        const DavResult del = m_dav.remove(row.remotePath);
        if (!del.ok()) {
            return fail(del, i18n("The picture could not be deleted in the cloud."));
        }
        if (row.type == MediaType::Video) {
            m_dav.remove(sidecarFor(row.remotePath)); // best effort: the thumbnail sidecar goes with its video
        }
    }
    if (localPart && !m_trashLocal(row.path)) {
        // the cloud copy may already be gone: reflect that, but report the failure
        if (cloudPart) {
            m_repo.updateCloud(row.id, 0, {}, {}, 0);
        }
        return {false, i18n("The local file could not be moved to the trash."), {}};
    }
    if (row.source == 1 || (scope == DeleteScope::Both)) {
        m_repo.removeByPaths({row.path});
    } else if (scope == DeleteScope::CloudOnly) { // local + cloud, the local copy stays
        m_repo.updateCloud(row.id, 0, {}, {}, 0);
    } else {                                      // LocalOnly: the picture lives on as a cloud row
        MediaRecord r = *m_repo.get(row.id);
        const QString remote = r.remotePath;
        QSqlQuery q(Database::connection());
        q.prepare(QStringLiteral("UPDATE media SET path = ?, folder = ?, source = 1 WHERE id = ?"));
        q.addBindValue(QString(QStringLiteral("nextcloud:") + remote));
        q.addBindValue(QString(QStringLiteral("nextcloud:") + parentOf(remote)));
        q.addBindValue(row.id);
        q.exec();
    }
    return {true, {}, {}};
}

CloudOps::OpResult CloudOps::saveLocally(const MediaRecord &row, const QString &targetDir)
{
    const DavResult down = m_dav.get(row.remotePath);
    if (!down.ok()) {
        return fail(down, i18n("The picture could not be downloaded."));
    }
    if (!QDir().mkpath(targetDir)) {
        return {false, i18n("The download folder cannot be created."), {}};
    }
    const QFileInfo name(row.name);
    QString target = targetDir + QLatin1Char('/') + row.name;
    for (int n = 2; QFileInfo::exists(target) && n < 10000; ++n) {
        target = targetDir + QLatin1Char('/') + name.completeBaseName() + QStringLiteral(" (%1).").arg(n) + name.suffix();
    }
    QFile f(target);
    if (!f.open(QIODevice::WriteOnly) || f.write(down.body) != down.body.size()) {
        f.remove();
        return {false, i18n("The picture could not be saved."), {}};
    }
    f.close();
    const timespec when{static_cast<time_t>(row.mtimeMs / 1000), static_cast<long>((row.mtimeMs % 1000) * 1000000)};
    FileTimes::restore(target, {when, when}); // same date as on the server
    return {true, {}, target};
}
