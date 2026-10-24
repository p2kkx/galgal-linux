#include "MediaRangeModel.h"

#include "MediaGridModel.h"

MediaRangeModel::MediaRangeModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int MediaRangeModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !m_source) {
        return 0;
    }
    return qMax(0, qMin(m_count, m_source->rowCount() - m_first));
}

QVariant MediaRangeModel::data(const QModelIndex &index, int role) const
{
    if (!m_source || !index.isValid() || index.row() >= rowCount()) {
        return {};
    }
    return m_source->data(m_source->index(m_first + index.row(), 0), role);
}

QHash<int, QByteArray> MediaRangeModel::roleNames() const
{
    // Fixed so that delegates see all roles even before `source` is assigned.
    return MediaGridModel::roles();
}

void MediaRangeModel::setSource(QAbstractItemModel *source)
{
    if (source == m_source) {
        return;
    }
    beginResetModel();
    if (m_source) {
        m_source->disconnect(this);
    }
    m_source = source;
    if (m_source) {
        connect(m_source, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &tl, const QModelIndex &br, const QList<int> &roles) {
            const int from = qMax(tl.row(), m_first) - m_first;
            const int to = qMin(br.row(), m_first + m_count - 1) - m_first;
            if (from <= to && to < rowCount()) {
                Q_EMIT dataChanged(index(from), index(to), roles);
            }
        });
        connect(m_source, &QAbstractItemModel::modelReset, this, [this] {
            beginResetModel();
            endResetModel();
        });
    }
    endResetModel();
    Q_EMIT sourceChanged();
}

void MediaRangeModel::setFirst(int first)
{
    if (first == m_first) {
        return;
    }
    m_first = first;
    if (rowCount() > 0) {
        Q_EMIT dataChanged(index(0), index(rowCount() - 1));
    }
    Q_EMIT firstChanged();
}

void MediaRangeModel::setCount(int count)
{
    if (count == m_count) {
        return;
    }
    beginResetModel();
    m_count = count;
    endResetModel();
    Q_EMIT countChanged();
}
