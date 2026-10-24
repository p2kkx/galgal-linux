#include "PersonsModel.h"

#include <KLocalizedString>

PersonsModel::PersonsModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void PersonsModel::reload()
{
    FaceRepository repo;
    QList<Row> rows;
    QList<PersonInfo> unknown;
    for (const PersonInfo &p : repo.persons()) {
        if (p.name.isEmpty()) {
            unknown.append(p);
            continue;
        }
        rows.append({p, p.name, {}});
    }
    std::sort(unknown.begin(), unknown.end(), [](const PersonInfo &a, const PersonInfo &b) { return a.id < b.id; });
    int n = 0;
    for (const PersonInfo &p : std::as_const(unknown)) {
        rows.append({p, i18n("Unknown #%1", ++n), {}});
    }
    for (Row &r : rows) {
        if (r.info.coverMediaId > 0) {
            for (const FaceRecord &f : repo.facesOf(r.info.coverMediaId)) {
                if (f.id == r.info.coverFaceId) {
                    r.cover = f.box;
                }
            }
        }
    }
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int PersonsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant PersonsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &r = m_rows[index.row()];
    switch (role) {
    case PersonIdRole:
        return r.info.id;
    case NameRole:
        return r.label;
    case NamedRole:
        return !r.info.name.isEmpty();
    case FaceCountRole:
        return r.info.faceCount;
    case ImageCountRole:
        return r.info.imageCount;
    case CoverMediaRole:
        return r.info.coverMediaId;
    case CoverXRole:
        return r.cover.x();
    case CoverYRole:
        return r.cover.y();
    case CoverWRole:
        return r.cover.width();
    case CoverHRole:
        return r.cover.height();
    }
    return {};
}

QHash<int, QByteArray> PersonsModel::roleNames() const
{
    return {{PersonIdRole, "personId"}, {NameRole, "name"}, {NamedRole, "named"}, {FaceCountRole, "faceCount"}, {ImageCountRole, "imageCount"},
            {CoverMediaRole, "coverMediaId"}, {CoverXRole, "coverX"}, {CoverYRole, "coverY"}, {CoverWRole, "coverW"}, {CoverHRole, "coverH"}};
}
