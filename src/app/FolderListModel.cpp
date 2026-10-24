#include "FolderListModel.h"

FolderListModel::FolderListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void FolderListModel::setExcludedFolders(const QStringList &folders)
{
    if (folders != m_excluded) {
        m_excluded = folders;
        Q_EMIT excludedFoldersChanged();
        reload();
    }
}

void FolderListModel::reload()
{
    MediaFilter filter;
    filter.excludedFolders = m_excluded;
    const QList<FolderInfo> folders = FolderRepository().folders(filter);
    beginResetModel();
    m_folders = folders;
    endResetModel();
}

int FolderListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_folders.size());
}

QVariant FolderListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_folders.size()) {
        return {};
    }
    const FolderInfo &f = m_folders[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return f.name;
    case PathRole:
        return f.path;
    case CountRole:
        return f.count;
    case CoverRole:
        return f.coverMediaId;
    }
    return {};
}

QHash<int, QByteArray> FolderListModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {CountRole, "count"}, {CoverRole, "coverMediaId"}};
}
