#include "ShareController.h"

#include <QFileInfo>
#include <QLibraryInfo>
#include <QMimeDatabase>
#include <QUrl>
#include <QtConcurrent>

#include "KidsMode.h"
#include "MetadataReader.h"
#include "XmpTags.h"

ShareController::ShareController(CloudFile cloudFile, QObject *parent)
    : QObject(parent)
    , m_cloud(std::move(cloudFile))
{
    connect(&m_watcher, &QFutureWatcher<QVariantMap>::finished, this, [this] { Q_EMIT prepared(m_watcher.result()); });
}

ShareController::~ShareController()
{
    m_watcher.waitForFinished();
}

bool ShareController::purposeAvailable()
{
    return QFileInfo::exists(QLibraryInfo::path(QLibraryInfo::QmlImportsPath) + QStringLiteral("/org/kde/purpose/qmldir"));
}

void ShareController::prepare(const QList<qint64> &ids)
{
    if (KidsMode::active()) { // nothing leaves in kids mode
        Q_EMIT prepared({{QStringLiteral("urls"), QStringList()}, {QStringLiteral("mimeType"), QString()}, {QStringLiteral("missing"), int(ids.size())}, {QStringLiteral("hasMetadata"), false}});
        return;
    }
    if (m_watcher.isRunning()) {
        return;
    }
    m_watcher.setFuture(QtConcurrent::run([this, ids] { return compute(ids); }));
}

QVariantMap ShareController::compute(const QList<qint64> &ids) const
{
    QStringList urls;
    QStringList mimes;
    int missing = 0;
    bool metadata = false;
    MediaRepository repo;
    QMimeDatabase mimeDb;
    for (const qint64 id : ids) {
        const auto row = repo.get(id);
        if (!row) {
            ++missing;
            continue;
        }
        QString path = row->path;
        if (row->source == 1) {
            const std::optional<QString> local = m_cloud ? m_cloud(*row) : std::nullopt;
            if (!local) {
                ++missing;
                continue;
            }
            path = *local;
        }
        if (!QFileInfo(path).isFile()) {
            ++missing;
            continue;
        }
        urls << QUrl::fromLocalFile(path).toString();
        mimes << mimeDb.mimeTypeForFile(path).name();
        if (!metadata) {
            const XmpTagData x = XmpTags::read(path);
            const ImageMetadata m = MetadataReader::read(path);
            metadata = !x.subjects.isEmpty() || !x.galgalTags.isEmpty() || !x.faceNames.isEmpty() || (m.lat && m.lon);
        }
    }
    mimes.removeDuplicates();
    QString mime = mimes.size() == 1 ? mimes.first() : QString();
    if (mimes.size() > 1) {
        mime = mimes.first().section(QLatin1Char('/'), 0, 0) + QStringLiteral("/*");
        for (const QString &m : std::as_const(mimes)) {
            if (m.section(QLatin1Char('/'), 0, 0) != mime.section(QLatin1Char('/'), 0, 0)) {
                mime = QStringLiteral("*/*");
            }
        }
    }
    return {{QStringLiteral("urls"), urls}, {QStringLiteral("mimeType"), mime}, {QStringLiteral("missing"), missing}, {QStringLiteral("hasMetadata"), metadata}};
}
