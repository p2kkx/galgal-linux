#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "AlbumRepository.h"
#include "MediaRepository.h"
#include "WebDavClient.h"

// Adding pictures that exist only on this computer to an album: upload them to `<uploadsDir>/<album>/` (and link the row to
// the cloud copy) or keep a local-only entry that other devices will not see. Nothing is ever decided silently: a failed
// upload adds nothing.
class AlbumUploader
{
public:
    enum class Decision { Upload, LocalOnly };
    struct Result {
        int uploaded = 0, linkedLocalOnly = 0, failed = 0;
        QStringList errors;
    };

    AlbumUploader(WebDavClient &dav, AlbumRepository &albums, MediaRepository &media, const QString &uploadsDir);

    static bool isLocalOnly(const MediaRecord &row) { return row.source == 0; }
    // Pictures that are (also) in the cloud are added as they are; `decision` applies to the local-only ones.
    Result add(qint64 albumId, const QList<qint64> &mediaIds, Decision decision);

private:
    WebDavClient &m_dav;
    AlbumRepository &m_albums;
    MediaRepository &m_media;
    QString m_uploadsDir;
};
