#pragma once

#include <QObject>
#include <QSet>
#include <QVariantMap>

#include "GalleryController.h"
#include "MediaGridModel.h"
#include "MediaRepository.h"

// State of the full-screen viewer: current medium, navigation along the grid order, rotate, favorite, details.
class ViewerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(MediaGridModel *gridModel READ gridModel WRITE setGridModel NOTIFY gridModelChanged)
    Q_PROPERTY(GalleryController *gallery READ gallery WRITE setGallery NOTIFY galleryChanged)
    Q_PROPERTY(int currentRow READ currentRow WRITE setCurrentRow NOTIFY currentChanged)
    Q_PROPERTY(qint64 mediaId READ mediaId NOTIFY currentChanged)
    Q_PROPERTY(QString path READ path NOTIFY currentChanged)
    Q_PROPERTY(QString name READ name NOTIFY currentChanged)
    Q_PROPERTY(bool isVideo READ isVideo NOTIFY currentChanged)
    Q_PROPERTY(bool isAnimated READ isAnimated NOTIFY currentChanged)
    Q_PROPERTY(int source READ source NOTIFY currentChanged)
    Q_PROPERTY(bool favorite READ favorite NOTIFY currentChanged)
    Q_PROPERTY(int version READ version NOTIFY currentChanged)
    Q_PROPERTY(qint64 stamp READ stamp NOTIFY currentChanged)
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY currentChanged)
    Q_PROPERTY(bool hasPrevious READ hasPrevious NOTIFY currentChanged)
    Q_PROPERTY(qint64 nextId READ nextId NOTIFY currentChanged)
    Q_PROPERTY(qint64 previousId READ previousId NOTIFY currentChanged)

public:
    explicit ViewerController(QObject *parent = nullptr);

    MediaGridModel *gridModel() const { return m_model; }
    void setGridModel(MediaGridModel *model);
    GalleryController *gallery() const { return m_gallery; }
    void setGallery(GalleryController *gallery);
    int currentRow() const { return m_row; }
    void setCurrentRow(int row);
    qint64 mediaId() const { return m_record ? m_record->id : 0; }
    QString path() const { return m_record ? m_record->path : QString(); }
    QString name() const { return m_record ? m_record->name : QString(); }
    bool isVideo() const { return m_record && m_record->type == MediaType::Video; }
    bool isAnimated() const;
    int source() const { return m_record ? m_record->source : 0; } // 0 local, 1 only cloud, 2 local + cloud
    bool favorite() const { return m_record && m_record->favorite; }
    int version() const { return m_record ? m_record->orientation : 1; }
    qint64 stamp() const { return m_record ? mediaStamp(*m_record) : 0; }
    bool hasNext() const { return m_model && m_model->nextMediaRow(m_row, 1) >= 0; }
    bool hasPrevious() const { return m_model && m_model->nextMediaRow(m_row, -1) >= 0; }
    qint64 nextId() const { return m_model ? m_model->mediaIdAt(m_model->nextMediaRow(m_row, 1)) : 0; }
    qint64 previousId() const { return m_model ? m_model->mediaIdAt(m_model->nextMediaRow(m_row, -1)) : 0; }

    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void rotate(bool clockwise);
    Q_INVOKABLE void toggleFavorite();
    // Moves to the trash and shows the next medium at once; a second call for the same file is ignored.
    Q_INVOKABLE void trashCurrent();
    Q_INVOKABLE QVariantMap details() const;

Q_SIGNALS:
    void gridModelChanged();
    void galleryChanged();
    void currentChanged();
    void message(const QString &text);
    // The current medium is gone from the model and there is nowhere to go.
    void closeRequested();

private:
    void reloadRecord();
    void modelChanged();

    MediaGridModel *m_model = nullptr;
    GalleryController *m_gallery = nullptr;
    int m_row = -1;
    std::optional<MediaRecord> m_record;
    QSet<qint64> m_pendingTrash;
};
