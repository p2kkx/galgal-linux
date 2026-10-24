#pragma once

#include <QAbstractListModel>
#include <QList>

#include "MediaGridModel.h"

// Layout rows for a virtualised grid: a full-width header row per section followed by rows of up to
// `columns` tiles. Tiles of a row are the flat rows [firstRow, firstRow + tileCount) of the source model.
class GridRowsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(MediaGridModel *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IsHeaderRole = Qt::UserRole + 1,
        LabelRole,
        SectionIndexRole,
        CollapsedRole,
        SectionCountRole,
        FirstRowRole,
        TileCountRole,
    };

    explicit GridRowsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    MediaGridModel *source() const { return m_source; }
    void setSource(MediaGridModel *source);
    int count() const { return m_rows.size(); }
    int columns() const { return m_columns; }
    void setColumns(int columns);

    // Layout row of a section header (-1 if unknown); layout row containing a flat grid row.
    Q_INVOKABLE int layoutRowForSection(int section) const;
    Q_INVOKABLE int layoutRowForGridRow(int gridRow) const;

Q_SIGNALS:
    void sourceChanged();
    void columnsChanged();
    void countChanged();

private:
    struct Row {
        bool header;
        int section;
        int firstRow;
        int tiles;
    };

    void rebuild();
    void sectionToggled(int section);

    MediaGridModel *m_source = nullptr;
    int m_columns = 5;
    QList<Row> m_rows;
};
