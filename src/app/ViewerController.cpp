#include "KidsMode.h"
#include "ViewerController.h"

#include <KFormat>
#include <KLocalizedString>
#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>

#include "MetadataReader.h"
#include "Rotation.h"
#include "ThumbnailCache.h"

ViewerController::ViewerController(QObject *parent)
    : QObject(parent)
{
}

void ViewerController::setGridModel(MediaGridModel *model)
{
    if (model == m_model) {
        return;
    }
    if (m_model) {
        m_model->disconnect(this);
    }
    m_model = model;
    if (m_model) {
        connect(m_model, &QAbstractItemModel::modelReset, this, &ViewerController::modelChanged);
        connect(m_model, &MediaGridModel::reloaded, this, &ViewerController::modelChanged);
    }
    Q_EMIT gridModelChanged();
}

void ViewerController::setGallery(GalleryController *gallery)
{
    m_gallery = gallery;
    if (m_gallery) {
        connect(m_gallery, &GalleryController::trashFinished, this, [this] { m_pendingTrash.clear(); });
    }
    Q_EMIT galleryChanged();
}

void ViewerController::setCurrentRow(int row)
{
    if (!m_model || m_model->mediaIdAt(row) == 0) {
        return;
    }
    m_row = row;
    reloadRecord();
}

void ViewerController::reloadRecord()
{
    m_record = m_model ? MediaRepository().get(m_model->mediaIdAt(m_row)) : std::nullopt;
    Q_EMIT currentChanged();
}

// After the grid changed under us: find the current medium again, or step to a neighbour.
void ViewerController::modelChanged()
{
    if (!m_record) {
        return;
    }
    const int row = m_model->rowForMedia(m_record->id);
    if (row >= 0) {
        m_row = row;
        reloadRecord();
        return;
    }
    int target = m_model->nextMediaRow(qMin(m_row, m_model->rowCount()), -1);
    if (target < 0) {
        target = m_model->nextMediaRow(-1, 1);
    }
    if (target < 0) {
        m_record.reset();
        Q_EMIT currentChanged();
        Q_EMIT closeRequested();
        return;
    }
    setCurrentRow(target);
}

bool ViewerController::isAnimated() const
{
    if (!m_record) {
        return false;
    }
    const QString s = QFileInfo(m_record->path).suffix().toLower();
    return s == QLatin1String("gif") || s == QLatin1String("webp");
}

void ViewerController::next()
{
    if (m_model) {
        setCurrentRow(m_model->nextMediaRow(m_row, 1));
    }
}

void ViewerController::previous()
{
    if (m_model) {
        setCurrentRow(m_model->nextMediaRow(m_row, -1));
    }
}

void ViewerController::rotate(bool clockwise)
{
    if (KidsMode::active()) {
        return;
    }
    if (!m_record || isVideo()) {
        return;
    }
    const MediaRecord old = *m_record;
    int orientation = old.orientation;
    switch (::rotate(old.path, clockwise, &orientation)) {
    case RotateResult::Ok:
        break;
    case RotateResult::ReadOnly:
        Q_EMIT message(i18n("This file is write-protected and cannot be rotated."));
        return;
    case RotateResult::Unsupported:
        Q_EMIT message(i18n("This file type cannot be rotated losslessly (HEIC, AVIF, GIF and videos are not supported)."));
        return;
    case RotateResult::Failed:
        Q_EMIT message(i18n("Rotating failed; the file was left unchanged."));
        return;
    }
    MediaRepository().updateOrientation(old.id, orientation);
    ThumbnailCache(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/galgal-linux/thumbs")).invalidate(old);
    reloadRecord();
    if (m_gallery) {
        m_gallery->notifyChanged();
    }
}

void ViewerController::toggleFavorite()
{
    if (KidsMode::active()) {
        return;
    }
    if (!m_record) {
        return;
    }
    if (m_gallery) {
        m_gallery->setFavorite({m_record->id}, !m_record->favorite);
    } else {
        MediaRepository().setFavorite(m_record->id, !m_record->favorite);
    }
    reloadRecord();
}

void ViewerController::trashCurrent()
{
    if (KidsMode::active()) {
        return;
    }
    if (!m_record || !m_gallery || !m_model || m_pendingTrash.contains(m_record->id)) {
        return;
    }
    const qint64 id = m_record->id;
    m_pendingTrash.insert(id);
    int target = m_model->nextMediaRow(m_row, 1);
    if (target < 0) {
        target = m_model->nextMediaRow(m_row, -1);
    }
    m_gallery->trash({id});
    if (target < 0) {
        m_record.reset();
        Q_EMIT currentChanged();
        Q_EMIT closeRequested();
    } else {
        setCurrentRow(target);
    }
}

QVariantMap ViewerController::details() const
{
    QVariantMap out;
    if (!m_record) {
        return out;
    }
    const MediaRecord &r = *m_record;
    const QFileInfo fi(r.path);
    out[QStringLiteral("path")] = r.path;
    out[QStringLiteral("folder")] = r.folder;
    out[QStringLiteral("size")] = KFormat().formatByteSize(r.size);

    const ImageMetadata meta = isVideo() ? MetadataReader::readVideo(r.path) : MetadataReader::read(r.path);
    const auto tag = [&meta](const char *key) {
        for (const auto &t : meta.allTags) {
            if (t.first == QLatin1String(key)) {
                return t.second;
            }
        }
        return QString();
    };
    QVariantList curated;
    const auto add = [&curated](const QString &label, const QString &value) {
        if (!value.isEmpty()) {
            curated.append(QVariantMap{{QStringLiteral("label"), label}, {QStringLiteral("value"), value}});
        }
    };
    add(i18n("Date taken"), QLocale().toString(QDateTime::fromMSecsSinceEpoch(r.smartMs), QStringLiteral("d. MMMM yyyy, HH:mm:ss")));
    add(i18n("Modified"), QLocale().toString(fi.lastModified(), QStringLiteral("d. MMMM yyyy, HH:mm:ss")));
    if (meta.width > 0) {
        add(i18n("Resolution"), i18n("%1 × %2 (%3 MP)", meta.width, meta.height, QString::number(meta.width * double(meta.height) / 1e6, 'f', 1)));
    }
    add(i18n("Camera"), QString(tag("Exif.Image.Make") + QLatin1Char(' ') + tag("Exif.Image.Model")).trimmed());
    add(i18n("Exposure"), tag("Exif.Photo.ExposureTime"));
    add(i18n("Aperture"), tag("Exif.Photo.FNumber"));
    add(i18n("ISO"), tag("Exif.Photo.ISOSpeedRatings"));
    add(i18n("Focal length"), tag("Exif.Photo.FocalLength"));
    out[QStringLiteral("curated")] = curated;

    QVariantList all;
    for (const auto &t : meta.allTags) {
        all.append(QVariantMap{{QStringLiteral("label"), t.first}, {QStringLiteral("value"), t.second}});
    }
    out[QStringLiteral("all")] = all;
    return out;
}
