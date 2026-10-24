#include "TrashModel.h"

#include <QLocale>

TrashModel::TrashModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TrashModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_records.size();
}

QHash<int, QByteArray> TrashModel::roleNames() const
{
    return {{RecordIdRole, "recordId"}, {NameRole, "name"}, {MediaTypeRole, "mediaType"}, {TrashedAtRole, "trashedAt"}, {SelectedRole, "selected"}, {StampRole, "stamp"}};
}

QVariant TrashModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_records.size()) {
        return {};
    }
    const TrashRecord &r = m_records[index.row()];
    switch (role) {
    case RecordIdRole:
        return r.id;
    case NameRole:
        return r.name;
    case MediaTypeRole:
        return static_cast<int>(r.type);
    case TrashedAtRole:
        return QLocale().toString(QDateTime::fromMSecsSinceEpoch(r.trashedAtMs), QStringLiteral("d. MMMM yyyy, HH:mm"));
    case SelectedRole:
        return m_selected.contains(r.id);
    case StampRole:
        return r.trashedAtMs;
    }
    return {};
}

void TrashModel::setController(GalleryController *controller)
{
    if (controller == m_controller) {
        return;
    }
    m_controller = controller;
    if (m_controller) {
        connect(m_controller->trashService(), &TrashService::recordsChanged, this, &TrashModel::reload);
        reload();
    }
    Q_EMIT controllerChanged();
}

void TrashModel::reload()
{
    if (!m_controller) {
        return;
    }
    beginResetModel();
    m_records = m_controller->trashService()->records();
    QSet<qint64> ids;
    for (const TrashRecord &r : std::as_const(m_records)) {
        ids.insert(r.id);
    }
    m_selected.intersect(ids);
    endResetModel();
    Q_EMIT countChanged();
    Q_EMIT selectionChanged();
}

void TrashModel::toggle(int row)
{
    if (row < 0 || row >= m_records.size()) {
        return;
    }
    const qint64 id = m_records[row].id;
    if (!m_selected.remove(id)) {
        m_selected.insert(id);
    }
    Q_EMIT dataChanged(index(row), index(row), {SelectedRole});
    Q_EMIT selectionChanged();
}

void TrashModel::selectAll()
{
    for (const TrashRecord &r : std::as_const(m_records)) {
        m_selected.insert(r.id);
    }
    if (!m_records.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(m_records.size() - 1), {SelectedRole});
    }
    Q_EMIT selectionChanged();
}

void TrashModel::clearSelection()
{
    m_selected.clear();
    if (!m_records.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(m_records.size() - 1), {SelectedRole});
    }
    Q_EMIT selectionChanged();
}

QList<qint64> TrashModel::selectedIds() const
{
    return QList<qint64>(m_selected.cbegin(), m_selected.cend());
}

qint64 TrashModel::recordIdAt(int row) const
{
    return row >= 0 && row < m_records.size() ? m_records[row].id : 0;
}
