#include "AlbumModel.h"

AlbumModel::AlbumModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void AlbumModel::reload()
{
    const QList<Album> albums = AlbumRepository().albums();
    beginResetModel();
    m_albums = albums;
    endResetModel();
}

int AlbumModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_albums.size());
}

QVariant AlbumModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_albums.size()) {
        return {};
    }
    const Album &a = m_albums[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return a.name;
    case IdRole:
        return a.id;
    case CountRole:
        return a.itemCount;
    case CoverRole:
        return a.coverMediaId;
    }
    return {};
}

QHash<int, QByteArray> AlbumModel::roleNames() const
{
    return {{IdRole, "albumId"}, {NameRole, "name"}, {CountRole, "count"}, {CoverRole, "coverMediaId"}};
}
