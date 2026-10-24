#pragma once

#include <QAbstractListModel>

#include "AnalysisLog.h"

// The analysis log, newest first; a row with a mediaId opens that picture.
class LogModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { MessageRole = Qt::UserRole + 1, MediaIdRole, TimeRole };
    Q_ENUM(Roles)

    explicit LogModel(QObject *parent = nullptr);

    Q_INVOKABLE void reload();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    QList<AnalysisLogEntry> m_entries;
};
