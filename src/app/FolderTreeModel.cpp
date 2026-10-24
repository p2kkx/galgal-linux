#include "FolderTreeModel.h"

#include <QCollator>
#include <QDir>
#include <algorithm>

#include "FolderRepository.h"

namespace {
bool isInside(const QString &path, const QString &folder)
{
    return path == folder || path.startsWith(folder + QLatin1Char('/'));
}
}

FolderTreeModel::FolderTreeModel(QObject *parent)
    : QAbstractItemModel(parent)
{
}

FolderTreeModel::~FolderTreeModel() = default;

void FolderTreeModel::setRoots(const QStringList &roots)
{
    QStringList clean;
    for (const QString &r : roots) {
        const QString c = QDir::cleanPath(r);
        if (!c.isEmpty() && !clean.contains(c)) {
            clean << c;
        }
    }
    m_roots = clean;
    Q_EMIT rootsChanged();
    reload();
}

void FolderTreeModel::setExcludedFolders(const QStringList &folders)
{
    if (folders == m_excluded) {
        return;
    }
    m_excluded = folders;
    emitAllChanged();
}

void FolderTreeModel::reload()
{
    beginResetModel();
    m_top.clear();
    m_byPath.clear();
    const auto counts = FolderRepository().folderCounts();
    const auto ensure = [this](const QString &path, Node *parent, bool isRoot) -> Node * {
        if (Node *n = m_byPath.value(path)) {
            return n;
        }
        auto node = std::make_unique<Node>();
        node->path = path;
        node->name = isRoot ? path : path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
        node->parent = parent;
        node->isRoot = isRoot;
        Node *raw = node.get();
        (parent ? parent->children : m_top).push_back(std::move(node));
        m_byPath.insert(path, raw);
        return raw;
    };
    for (const QString &root : std::as_const(m_roots)) {
        Node *rootNode = ensure(root, nullptr, true);
        for (const auto &[folder, count] : counts) {
            if (!isInside(folder, root)) {
                continue;
            }
            Node *node = rootNode;
            QString path = root;
            const QStringList parts = folder.mid(root.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString &part : parts) {
                path += QLatin1Char('/') + part;
                node = ensure(path, node, false);
            }
            for (Node *n = node; n; n = n->parent) {
                n->count += count;
            }
        }
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    for (auto it = m_byPath.cbegin(); it != m_byPath.cend(); ++it) {
        auto &kids = it.value()->children;
        std::sort(kids.begin(), kids.end(), [&collator](const auto &a, const auto &b) { return collator.compare(a->name, b->name) < 0; });
    }
    endResetModel();
}

bool FolderTreeModel::isExcludedPath(const QString &path) const
{
    return std::any_of(m_excluded.cbegin(), m_excluded.cend(), [&path](const QString &e) { return isInside(path, e); });
}

int FolderTreeModel::checkState(const Node *node) const
{
    if (isExcludedPath(node->path)) {
        return Qt::Unchecked;
    }
    const QString prefix = node->path + QLatin1Char('/');
    const bool below = std::any_of(m_excluded.cbegin(), m_excluded.cend(), [&prefix](const QString &e) { return e.startsWith(prefix); });
    return below ? Qt::PartiallyChecked : Qt::Checked;
}

void FolderTreeModel::emitAllChanged()
{
    if (m_top.empty()) {
        return;
    }
    const std::function<void(const QModelIndex &)> walk = [&](const QModelIndex &parent) {
        const int rows = rowCount(parent);
        if (rows == 0) {
            return;
        }
        Q_EMIT dataChanged(index(0, 0, parent), index(rows - 1, 0, parent), {CheckStateRole});
        for (int i = 0; i < rows; ++i) {
            walk(index(i, 0, parent));
        }
    };
    walk({});
}

void FolderTreeModel::setExcluded(const QModelIndex &idx, bool excluded)
{
    const Node *node = idx.isValid() ? nodeAt(idx) : nullptr;
    if (!node) {
        return;
    }
    const QString path = node->path;
    const QString below = path + QLatin1Char('/');
    const QStringList before = m_excluded;
    if (excluded) {
        if (isExcludedPath(path)) {
            return; // already hidden through itself or a parent
        }
        m_excluded.removeIf([&below](const QString &e) { return e.startsWith(below); });
        m_excluded << path;
    } else {
        QString top;
        for (const QString &e : std::as_const(m_excluded)) {
            if (isInside(path, e)) {
                top = e;
            }
        }
        m_excluded.removeIf([&](const QString &e) { return e == top || e.startsWith(below); });
        if (!top.isEmpty() && top != path) {
            // the excluded parent stays hidden except for the way down to this folder: exclude the siblings on that way
            const Node *step = m_byPath.value(top);
            while (step && step->path != path) {
                const Node *next = nullptr;
                for (const auto &child : step->children) {
                    if (isInside(path, child->path)) {
                        next = child.get();
                    } else {
                        m_excluded << child->path;
                    }
                }
                step = next;
            }
        }
    }
    if (m_excluded != before) {
        emitAllChanged();
        Q_EMIT excludedFoldersChanged();
    }
}

int FolderTreeModel::rowOf(const Node *node) const
{
    const auto &siblings = node->parent ? node->parent->children : m_top;
    for (size_t i = 0; i < siblings.size(); ++i) {
        if (siblings[i].get() == node) {
            return int(i);
        }
    }
    return 0;
}

QModelIndex FolderTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    if (column != 0 || row < 0) {
        return {};
    }
    const auto &list = parent.isValid() ? nodeAt(parent)->children : m_top;
    return size_t(row) < list.size() ? createIndex(row, 0, list[size_t(row)].get()) : QModelIndex();
}

QModelIndex FolderTreeModel::parent(const QModelIndex &child) const
{
    const Node *node = child.isValid() ? nodeAt(child) : nullptr;
    if (!node || !node->parent) {
        return {};
    }
    return createIndex(rowOf(node->parent), 0, node->parent);
}

int FolderTreeModel::rowCount(const QModelIndex &parent) const
{
    if (parent.column() > 0) {
        return 0;
    }
    return int((parent.isValid() ? nodeAt(parent)->children : m_top).size());
}

int FolderTreeModel::columnCount(const QModelIndex &) const
{
    return 1;
}

QVariant FolderTreeModel::data(const QModelIndex &index, int role) const
{
    const Node *node = index.isValid() ? nodeAt(index) : nullptr;
    if (!node) {
        return {};
    }
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return node->name;
    case PathRole:
        return node->path;
    case CountRole:
        return node->count;
    case CheckStateRole:
        return checkState(node);
    case IsRootRole:
        return node->isRoot;
    }
    return {};
}

QHash<int, QByteArray> FolderTreeModel::roleNames() const
{
    return {{Qt::DisplayRole, "display"}, {NameRole, "name"}, {PathRole, "path"}, {CountRole, "count"}, {CheckStateRole, "checkState"}, {IsRootRole, "isRoot"}};
}
