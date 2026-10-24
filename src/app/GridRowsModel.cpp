#include "GridRowsModel.h"

#include "MediaGridModel.h"

GridRowsModel::GridRowsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(this, &QAbstractItemModel::rowsInserted, this, &GridRowsModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &GridRowsModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &GridRowsModel::countChanged);
}

int GridRowsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> GridRowsModel::roleNames() const
{
    return {
        {IsHeaderRole, "isHeader"},
        {LabelRole, "label"},
        {SectionIndexRole, "sectionIndex"},
        {CollapsedRole, "collapsed"},
        {SectionCountRole, "sectionCount"},
        {FirstRowRole, "firstRow"},
        {TileCountRole, "tileCount"},
    };
}

QVariant GridRowsModel::data(const QModelIndex &index, int role) const
{
    if (!m_source || !index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &r = m_rows[index.row()];
    switch (role) {
    case IsHeaderRole:
        return r.header;
    case LabelRole:
        return m_source->sectionLabel(r.section);
    case SectionIndexRole:
        return r.section;
    case CollapsedRole:
        return m_source->isSectionCollapsed(r.section);
    case SectionCountRole:
        return m_source->sectionMediaCount(r.section);
    case FirstRowRole:
        return r.firstRow;
    case TileCountRole:
        return r.tiles;
    }
    return {};
}

void GridRowsModel::setSource(MediaGridModel *source)
{
    if (source == m_source) {
        return;
    }
    beginResetModel();
    if (m_source) {
        m_source->disconnect(this);
    }
    m_source = source;
    rebuild();
    if (m_source) {
        connect(m_source, &QAbstractItemModel::modelReset, this, [this] {
            beginResetModel();
            rebuild();
            endResetModel();
        });
        connect(m_source, &MediaGridModel::sectionToggled, this, &GridRowsModel::sectionToggled);
    }
    endResetModel();
    Q_EMIT sourceChanged();
}

void GridRowsModel::setColumns(int columns)
{
    columns = qMax(1, columns);
    if (columns == m_columns) {
        return;
    }
    beginResetModel();
    m_columns = columns;
    rebuild();
    endResetModel();
    Q_EMIT columnsChanged();
}

void GridRowsModel::rebuild()
{
    m_rows.clear();
    if (!m_source) {
        return;
    }
    for (int s = 0; s < m_source->sectionTotal(); ++s) {
        const int headerRow = m_source->rowForSection(s);
        m_rows.append({true, s, headerRow, 0});
        const int n = m_source->sectionMediaCount(s);
        for (int k = 0; k * m_columns < n; ++k) {
            m_rows.append({false, s, headerRow + 1 + k * m_columns, qMin(m_columns, n - k * m_columns)});
        }
    }
}

void GridRowsModel::sectionToggled(int section)
{
    const int header = layoutRowForSection(section);
    if (header < 0) {
        return;
    }
    int end = header + 1;
    while (end < m_rows.size() && m_rows[end].section == section) {
        ++end;
    }
    const int oldTileRows = end - header - 1;
    const int n = m_source->sectionMediaCount(section);
    const int newTileRows = (n + m_columns - 1) / m_columns;
    if (newTileRows < oldTileRows) {
        beginRemoveRows({}, header + 1, header + oldTileRows);
        rebuild();
        endRemoveRows();
    } else if (newTileRows > oldTileRows) {
        beginInsertRows({}, header + 1, header + newTileRows);
        rebuild();
        endInsertRows();
    } else {
        rebuild();
    }
    Q_EMIT dataChanged(index(header), index(header), {CollapsedRole, SectionCountRole});
    const int after = header + 1 + newTileRows;
    if (after < m_rows.size()) {
        Q_EMIT dataChanged(index(after), index(m_rows.size() - 1), {FirstRowRole});
    }
}

int GridRowsModel::layoutRowForSection(int section) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].header && m_rows[i].section == section) {
            return i;
        }
    }
    return -1;
}

int GridRowsModel::layoutRowForGridRow(int gridRow) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &r = m_rows[i];
        if (r.header ? r.firstRow == gridRow : (gridRow >= r.firstRow && gridRow < r.firstRow + r.tiles)) {
            return i;
        }
    }
    return -1;
}
