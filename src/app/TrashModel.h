#pragma once

#include <QAbstractListModel>
#include <QSet>

#include "GalleryController.h"

// The records of what this app moved to the trash, newest first, with a simple toggle selection.
class TrashModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(GalleryController *controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)

public:
    enum Roles { RecordIdRole = Qt::UserRole + 1, NameRole, MediaTypeRole, TrashedAtRole, SelectedRole, StampRole };

    explicit TrashModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    GalleryController *controller() const { return m_controller; }
    void setController(GalleryController *controller);
    int selectedCount() const { return m_selected.size(); }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QList<qint64> selectedIds() const;
    Q_INVOKABLE qint64 recordIdAt(int row) const;

Q_SIGNALS:
    void controllerChanged();
    void countChanged();
    void selectionChanged();

private:
    GalleryController *m_controller = nullptr;
    QList<TrashRecord> m_records;
    QSet<qint64> m_selected;
};
