#pragma once

#include <QAbstractListModel>

#include "AlbumRepository.h"

// Albums for the circle grid: name, number of entries, cover picture.
class AlbumModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, CountRole, CoverRole };
    Q_ENUM(Roles)

    explicit AlbumModel(QObject *parent = nullptr);

    Q_INVOKABLE void reload();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    QList<Album> m_albums;
};
