#pragma once

#include <QAbstractListModel>
#include <QStringList>

#include "FolderRepository.h"

// Folders that directly hold media (name, count, cover), without excluded folders.
class FolderListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QStringList excludedFolders READ excludedFolders WRITE setExcludedFolders NOTIFY excludedFoldersChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, CountRole, CoverRole };
    Q_ENUM(Roles)

    explicit FolderListModel(QObject *parent = nullptr);

    QStringList excludedFolders() const { return m_excluded; }
    void setExcludedFolders(const QStringList &folders);
    Q_INVOKABLE void reload();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void excludedFoldersChanged();

private:
    QList<FolderInfo> m_folders;
    QStringList m_excluded;
};
