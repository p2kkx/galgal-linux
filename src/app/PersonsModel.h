#pragma once

#include <QAbstractListModel>

#include "FaceRepository.h"

// People for the circle grid: named ones first, then "Unknown #n" in the order they were found.
class PersonsModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { PersonIdRole = Qt::UserRole + 1, NameRole, NamedRole, FaceCountRole, ImageCountRole, CoverMediaRole, CoverXRole, CoverYRole, CoverWRole, CoverHRole };
    Q_ENUM(Roles)

    explicit PersonsModel(QObject *parent = nullptr);

    Q_INVOKABLE void reload();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    struct Row {
        PersonInfo info;
        QString label;
        QRectF cover;
    };
    QList<Row> m_rows;
};
