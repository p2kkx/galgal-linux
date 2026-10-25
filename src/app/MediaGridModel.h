#pragma once

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QSet>
#include <QVariantList>

#include "MediaRepository.h"
#include "Sections.h"

// Flat model for the gallery grid: one row per section header and one per (non-collapsed) medium.
class MediaGridModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)
    Q_PROPERTY(bool favoritesOnly READ favoritesOnly WRITE setFavoritesOnly NOTIFY favoritesOnlyChanged)
    Q_PROPERTY(QString tag READ tag WRITE setTag NOTIFY filterChanged)
    Q_PROPERTY(double minConfidence READ minConfidence WRITE setMinConfidence NOTIFY filterChanged)
    Q_PROPERTY(QStringList excludedFolders READ excludedFolders WRITE setExcludedFolders NOTIFY filterChanged)
    Q_PROPERTY(qint64 albumId READ albumId WRITE setAlbumId NOTIFY filterChanged)
    Q_PROPERTY(qint64 personId READ personId WRITE setPersonId NOTIFY filterChanged)
    Q_PROPERTY(qint64 onlyId READ onlyId WRITE setOnlyId NOTIFY filterChanged) // exactly this picture (opened from outside)
    Q_PROPERTY(int mediaType READ mediaType WRITE setMediaType NOTIFY filterChanged) // -1 all, 0 photos, 1 videos
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY filterChanged)
    Q_PROPERTY(QVariantList jumpMarks READ jumpMarks NOTIFY jumpMarksChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(int mediaCount READ mediaCount NOTIFY reloaded)

public:
    enum Roles {
        IsHeaderRole = Qt::UserRole + 1,
        MediaIdRole,
        LabelRole,
        MediaTypeRole,
        DurationMsRole,
        FavoriteRole,
        SectionIndexRole,
        CollapsedRole,
        SelectedRole,
        SectionCountRole,
        NameRole,
        OrientationRole,
        StampRole,
        SourceRole,
    };
    Q_ENUM(Roles)

    explicit MediaGridModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return roles(); }
    static QHash<int, QByteArray> roles();

    int sortMode() const { return m_sortMode; }
    void setSortMode(int mode);
    bool favoritesOnly() const { return m_favoritesOnly; }
    void setFavoritesOnly(bool on);
    QString tag() const { return m_filter.tag; }
    void setTag(const QString &tag);
    double minConfidence() const { return m_filter.minConfidence; }
    void setMinConfidence(double value);
    QStringList excludedFolders() const { return m_filter.excludedFolders; }
    void setExcludedFolders(const QStringList &folders);
    int mediaType() const { return m_filter.type ? static_cast<int>(*m_filter.type) : -1; }
    void setMediaType(int type);
    qint64 albumId() const { return m_filter.albumId; }
    qint64 personId() const { return m_filter.personId; }
    qint64 onlyId() const { return m_filter.onlyId; }
    void setOnlyId(qint64 id);
    void setPersonId(qint64 id);
    // Restricts the grid to the full text search result (see SearchIndex); dates are "yyyy-MM-dd" or empty.
    Q_INVOKABLE void setSearch(const QString &text, bool name, bool tags, bool people, bool ocr, const QString &from, const QString &to);
    Q_INVOKABLE void clearSearch();
    // Only pictures with a position inside the box (west > east crosses the antimeridian).
    Q_INVOKABLE void setBounds(double south, double west, double north, double east);
    Q_INVOKABLE void clearBounds();
    void setAlbumId(qint64 id);
    QString folder() const { return m_filter.folder; }
    void setFolder(const QString &folder);
    QVariantList jumpMarks() const { return m_jumpMarks; }
    int selectedCount() const { return m_selected.size(); }
    int mediaCount() const { return m_records.size(); }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void toggleSection(int sectionIndex);
    // Opens the section that holds the medium if it is collapsed.
    Q_INVOKABLE void revealMedia(qint64 id);
    Q_INVOKABLE int rowForSection(int sectionIndex) const;
    int sectionTotal() const { return m_sections.size(); }
    QString sectionLabel(int s) const { return m_sections.value(s).label; }
    int sectionMediaCount(int s) const; // visible media rows of the section (0 when collapsed)
    bool isSectionCollapsed(int s) const { return m_collapsed.contains(m_sections.value(s).label); }
    Q_INVOKABLE int rowForMedia(qint64 id) const;
    Q_INVOKABLE qint64 mediaIdAt(int row) const;
    Q_INVOKABLE QList<qint64> allMediaIds() const; // every picture of the current view, in grid order
    // Next/previous medium row skipping headers; -1 at the ends.
    Q_INVOKABLE int nextMediaRow(int row, int step) const;

    Q_INVOKABLE void select(int row, int modifiers);
    Q_INVOKABLE QList<qint64> selectedIds() const;
    Q_INVOKABLE void clearSelection();
    // Replaces (or extends) the selection by the given media ids, e.g. from a rubber band.
    Q_INVOKABLE void selectIds(const QList<qint64> &ids, bool additive);

Q_SIGNALS:
    void sortModeChanged();
    void favoritesOnlyChanged();
    void filterChanged();
    void jumpMarksChanged();
    void selectionChanged();
    void reloaded();
    void sectionToggled(int sectionIndex);

private:
    struct Row {
        bool header;
        int index; // section index for headers, record index otherwise
    };

    void apply(const QList<MediaRecord> &records);
    void rebuildRows();
    void rebuildJumpMarks();
    void emitSelectionRoleChanged();
    static bool sameList(const QList<MediaRecord> &a, const QList<MediaRecord> &b);

    QList<MediaRecord> m_records;
    QList<Section> m_sections;
    QList<Row> m_rows;
    QList<int> m_sectionRow; // row of each section header
    QSet<QString> m_collapsed;
    QSet<qint64> m_selected;
    qint64 m_anchorId = 0;
    QVariantList m_jumpMarks;
    int m_sortMode = 0;
    bool m_favoritesOnly = false;
    MediaFilter m_filter; // tag, minConfidence, folder (favorites come from m_favoritesOnly)
    bool m_loading = false;
    bool m_reloadQueued = false;
    int m_loadedSortMode = -1;
    int m_sortModeApplied = -1;
};
