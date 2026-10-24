#pragma once

#include <QAbstractItemModel>
#include <QHash>
#include <QStringList>
#include <memory>

// Folder tree below the library roots with exclusion check boxes. Exclusion hides folders (the index keeps their rows);
// `excludedFolders` holds the topmost excluded paths only.
class FolderTreeModel : public QAbstractItemModel
{
    Q_OBJECT
    Q_PROPERTY(QStringList roots READ roots WRITE setRoots NOTIFY rootsChanged)
    Q_PROPERTY(QStringList excludedFolders READ excludedFolders WRITE setExcludedFolders NOTIFY excludedFoldersChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, CountRole, CheckStateRole, IsRootRole, LockedRole };
    Q_ENUM(Roles)

    explicit FolderTreeModel(QObject *parent = nullptr);
    ~FolderTreeModel() override;

    QStringList roots() const { return m_roots; }
    void setRoots(const QStringList &roots);
    QStringList excludedFolders() const { return m_excluded; }
    void setExcludedFolders(const QStringList &folders); // from the settings, does not emit excludedFoldersChanged

    Q_INVOKABLE void reload();
    // LockedRole: hidden only because a parent folder is excluded; such a folder cannot be included on its own.
    // Unchecked = excluded (or inside an excluded folder), PartiallyChecked = something below is excluded.
    Q_INVOKABLE void setExcluded(const QModelIndex &index, bool excluded);

    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void rootsChanged();
    void excludedFoldersChanged();

private:
    struct Node {
        QString path, name;
        int count = 0; // recursive
        Node *parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;
        bool isRoot = false;
    };

    Node *nodeAt(const QModelIndex &index) const { return static_cast<Node *>(index.internalPointer()); }
    int rowOf(const Node *node) const;
    bool isExcludedPath(const QString &path) const;
    int checkState(const Node *node) const;
    void emitAllChanged();

    QStringList m_roots;
    QStringList m_excluded;
    std::vector<std::unique_ptr<Node>> m_top;
    QHash<QString, Node *> m_byPath;
};
