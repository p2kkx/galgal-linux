#include "LogModel.h"

#include <QDateTime>
#include <QLocale>

LogModel::LogModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void LogModel::reload()
{
    const auto entries = AnalysisLog().entries(500);
    beginResetModel();
    m_entries = entries;
    endResetModel();
}

int LogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant LogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) {
        return {};
    }
    const AnalysisLogEntry &e = m_entries[index.row()];
    switch (role) {
    case MessageRole:
        return e.message;
    case MediaIdRole:
        return e.mediaId;
    case TimeRole:
        return QLocale().toString(QDateTime::fromMSecsSinceEpoch(e.tsMs), QLocale::ShortFormat);
    }
    return {};
}

QHash<int, QByteArray> LogModel::roleNames() const
{
    return {{MessageRole, "message"}, {MediaIdRole, "mediaId"}, {TimeRole, "time"}};
}
