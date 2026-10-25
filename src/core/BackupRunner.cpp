#include "BackupRunner.h"

#include <KLocalizedString>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>

namespace {

QSet<QString> extensionSet(const QString &list)
{
    QSet<QString> out;
    for (QString e : list.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        e = e.trimmed().toLower();
        if (e.startsWith(QLatin1Char('.'))) {
            e = e.mid(1);
        }
        if (!e.isEmpty()) {
            out.insert(e);
        }
    }
    return out;
}

QString parentOf(const QString &path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

// "/a/x.jpg" -> "/a/x (2).jpg"
QString withCounter(const QString &remote, int n)
{
    const int slash = remote.lastIndexOf(QLatin1Char('/'));
    const QString dir = remote.left(slash + 1), name = remote.mid(slash + 1);
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0) {
        return dir + name + QStringLiteral(" (%1)").arg(n);
    }
    return dir + name.left(dot) + QStringLiteral(" (%1)").arg(n) + name.mid(dot);
}

bool isOurTemp(const QString &name)
{
    return name.contains(QStringLiteral(".galgal-tmp.")) || name.contains(QStringLiteral(".galgal-xmp."));
}

}

BackupRunner::BackupRunner(std::function<std::unique_ptr<WebDavClient>()> clientFactory, AnalysisConditions conditions)
    : m_factory(std::move(clientFactory))
    , m_conditions(std::move(conditions))
{
}

BackupRunner::Stats BackupRunner::runPair(const BackupPair &pair, std::atomic_bool *cancel)
{
    Stats stats;
    BackupRepository repo;
    const QFileInfo root(pair.localPath);
    if (!root.isDir()) {
        repo.log(pair.id, pair.localPath, {}, false, i18n("The local folder does not exist."));
        ++stats.failed;
        return stats;
    }
    // a pair that insists on an unmetered connection waits; the machine-wide switch does not apply to pairs without it
    AnalysisConditions conditions = m_conditions;
    conditions.onlyUnmetered = conditions.onlyUnmetered && pair.unmeteredOnly;
    if (!conditions.allowed()) {
        stats.paused = true;
        return stats;
    }
    const auto dav = m_factory ? m_factory() : nullptr;
    if (!dav) {
        stats.unauthorized = true;
        return stats;
    }
    dav->setCancelFlag(cancel);

    const QSet<QString> excluded = extensionSet(pair.excludedExt);
    QStringList files;
    QDir::Filters filters = QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks | QDir::Dirs;
    if (!pair.skipHidden) {
        filters |= QDir::Hidden;
    }
    QDirIterator it(pair.localPath, filters, pair.includeSub ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        if (fi.isDir()) {
            continue;
        }
        if (isOurTemp(fi.fileName()) || excluded.contains(fi.suffix().toLower())) {
            continue;
        }
        files << fi.absoluteFilePath();
    }
    files.sort();

    const QDir base(pair.localPath);
    for (const QString &path : std::as_const(files)) {
        if (cancel && cancel->load()) {
            stats.cancelled = true;
            return stats;
        }
        if (!conditions.allowed()) {
            stats.paused = true;
            return stats;
        }
        const QString rel = base.relativeFilePath(path);
        QFileInfo before(path);
        const qint64 mtime = before.lastModified().toMSecsSinceEpoch(), size = before.size();
        if (const auto known = repo.fileState(pair.id, rel); known && known->mtimeMs == mtime && known->size == size) {
            ++stats.skipped;
            continue;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            repo.log(pair.id, rel, {}, false, i18n("%1 cannot be read.", rel));
            ++stats.failed;
            continue;
        }
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(&file);
        const QString digest = QString::fromLatin1(hash.result().toHex());
        if (m_afterHash) {
            m_afterHash(path);
        }
        const QFileInfo after(path);
        if (after.size() != size || after.lastModified().toMSecsSinceEpoch() != mtime) {
            repo.log(pair.id, rel, {}, false, i18n("The file changed while it was read; it is tried again next time."));
            ++stats.failed;
            continue;
        }
        if (const auto already = repo.uploadByHash(digest)) {
            repo.recordFile(pair.id, rel, mtime, size, *already); // the same content is on the server already
            ++stats.skipped;
            continue;
        }
        QString target = pair.remotePath;
        if (!target.startsWith(QLatin1Char('/'))) {
            target.prepend(QLatin1Char('/'));
        }
        const QString wanted = (target.endsWith(QLatin1Char('/')) ? target : target + QLatin1Char('/')) + rel;
        const DavResult dir = dav->mkcolRecursive(parentOf(wanted));
        auto stopOn = [&](const DavResult &r) {
            if (r.status == 0 && cancel && cancel->load()) { // aborted by the user, not offline
                stats.cancelled = true;
                return true;
            }
            if (r.status == 0) {
                stats.offline = true;
                repo.log(pair.id, rel, {}, false, r.error);
                return true;
            }
            if (r.unauthorized()) {
                stats.unauthorized = true;
                repo.log(pair.id, rel, {}, false, i18n("The server rejected the login (the app password may have been revoked). Please connect again."));
                return true;
            }
            return false;
        };
        if (stopOn(dir)) {
            return stats;
        }
        if (!dir.ok()) {
            repo.log(pair.id, rel, wanted, false, dir.error);
            ++stats.failed;
            continue;
        }
        QString remote = wanted;
        DavResult put;
        for (int n = 1; n < 1000; ++n) {
            put = dav->putFile(remote, &file, before.lastModified(), true);
            if (put.status != 412) {
                break;
            }
            remote = withCounter(wanted, n + 1); // taken: never overwrite
        }
        if (stopOn(put)) {
            return stats;
        }
        if (!put.ok()) {
            repo.log(pair.id, rel, remote, false, put.error);
            ++stats.failed;
            continue;
        }
        if (m_afterUpload) {
            m_afterUpload(path);
        }
        const QFileInfo sent(path);
        if (sent.size() != size || sent.lastModified().toMSecsSinceEpoch() != mtime) {
            // the stream may contain a mix of old and new content: what the server holds is not what was hashed
            repo.log(pair.id, rel, remote, false, i18n("The file changed while it was uploaded; it is tried again next time."));
            ++stats.failed;
            continue;
        }
        repo.recordFile(pair.id, rel, mtime, size, remote);
        repo.recordUpload(digest, remote);
        repo.log(pair.id, rel, remote, true, {});
        ++stats.uploaded;
    }
    if (stats.failed == 0 || stats.uploaded > 0) {
        repo.setLastSync(pair.id, QDateTime::currentMSecsSinceEpoch());
    }
    repo.prune();
    return stats;
}
