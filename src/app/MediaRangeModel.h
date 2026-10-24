#pragma once

#include <QAbstractListModel>

// A window of `count` rows starting at `first` of a flat source model (the tiles of one grid row).
class MediaRangeModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int first READ first WRITE setFirst NOTIFY firstChanged)
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)

public:
    explicit MediaRangeModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QAbstractItemModel *source() const { return m_source; }
    void setSource(QAbstractItemModel *source);
    int first() const { return m_first; }
    void setFirst(int first);
    int count() const { return m_count; }
    void setCount(int count);

Q_SIGNALS:
    void sourceChanged();
    void firstChanged();
    void countChanged();

private:
    QAbstractItemModel *m_source = nullptr;
    int m_first = 0;
    int m_count = 0;
};
