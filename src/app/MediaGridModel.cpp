#include "MediaGridModel.h"

#include "SearchIndex.h"

#include <QDateTime>
#include <QLocale>
#include <QtConcurrent>

MediaGridModel::MediaGridModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int MediaGridModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> MediaGridModel::roles()
{
    return {
        {IsHeaderRole, "isHeader"},
        {MediaIdRole, "mediaId"},
        {LabelRole, "label"},
        {MediaTypeRole, "mediaType"},
        {DurationMsRole, "durationMs"},
        {FavoriteRole, "favorite"},
        {SectionIndexRole, "sectionIndex"},
        {CollapsedRole, "collapsed"},
        {SelectedRole, "selected"},
        {SectionCountRole, "sectionCount"},
        {NameRole, "name"},
        {OrientationRole, "orientation"},
        {StampRole, "stamp"},
        {SourceRole, "source"},
    };
}

QVariant MediaGridModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    if (row.header) {
        const Section &s = m_sections[row.index];
        switch (role) {
        case IsHeaderRole:
            return true;
        case LabelRole:
            return s.label;
        case SectionIndexRole:
            return row.index;
        case CollapsedRole:
            return m_collapsed.contains(s.label);
        case SectionCountRole:
            return s.count;
        case SelectedRole:
        case FavoriteRole:
            return false;
        default:
            return {};
        }
    }
    const MediaRecord &r = m_records[row.index];
    switch (role) {
    case IsHeaderRole:
        return false;
    case MediaIdRole:
        return r.id;
    case MediaTypeRole:
        return static_cast<int>(r.type);
    case DurationMsRole:
        return r.durationMs;
    case FavoriteRole:
        return r.favorite;
    case SelectedRole:
        return m_selected.contains(r.id);
    case NameRole:
        return r.name;
    case OrientationRole:
        return r.orientation;
    case StampRole:
        return mediaStamp(r);
    case SourceRole:
        return r.source;
    case SectionIndexRole: {
        int lo = 0, hi = m_sections.size() - 1;
        while (lo < hi) {
            const int mid = (lo + hi + 1) / 2;
            if (m_sections[mid].firstIndex <= row.index) {
                lo = mid;
            } else {
                hi = mid - 1;
            }
        }
        return lo;
    }
    default:
        return {};
    }
}

void MediaGridModel::setSortMode(int mode)
{
    if (mode == m_sortMode) {
        return;
    }
    m_sortMode = mode;
    Q_EMIT sortModeChanged();
    reload();
}

void MediaGridModel::setFavoritesOnly(bool on)
{
    if (on == m_favoritesOnly) {
        return;
    }
    m_favoritesOnly = on;
    Q_EMIT favoritesOnlyChanged();
    reload();
}

void MediaGridModel::setTag(const QString &tag)
{
    if (tag != m_filter.tag) {
        m_filter.tag = tag;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setMinConfidence(double value)
{
    if (!qFuzzyCompare(1 + value, 1 + m_filter.minConfidence)) {
        m_filter.minConfidence = value;
        Q_EMIT filterChanged();
        if (!m_filter.tag.isEmpty()) {
            reload();
        }
    }
}

void MediaGridModel::setExcludedFolders(const QStringList &folders)
{
    if (folders != m_filter.excludedFolders) {
        m_filter.excludedFolders = folders;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::revealMedia(qint64 id)
{
    for (int i = 0; i < m_records.size(); ++i) {
        if (m_records[i].id != id) {
            continue;
        }
        for (int s = 0; s < m_sections.size(); ++s) {
            if (i >= m_sections[s].firstIndex && i < m_sections[s].firstIndex + m_sections[s].count) {
                if (isSectionCollapsed(s)) {
                    toggleSection(s);
                }
                return;
            }
        }
        return;
    }
}

void MediaGridModel::setMediaType(int type)
{
    const std::optional<MediaType> wanted = type < 0 ? std::nullopt : std::optional<MediaType>(static_cast<MediaType>(type));
    if (wanted != m_filter.type) {
        m_filter.type = wanted;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setAlbumId(qint64 id)
{
    if (id != m_filter.albumId) {
        m_filter.albumId = id;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setPersonId(qint64 id)
{
    if (id != m_filter.personId) {
        m_filter.personId = id;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setSearch(const QString &text, bool name, bool tags, bool people, bool ocr, const QString &from, const QString &to)
{
    SearchQuery q;
    q.text = text;
    q.useName = name;
    q.useTags = tags;
    q.usePeople = people;
    q.useOcr = ocr;
    const QDate f = QDate::fromString(from, Qt::ISODate), t = QDate::fromString(to, Qt::ISODate);
    if (f.isValid()) {
        q.from = f;
    }
    if (t.isValid()) {
        q.to = t;
    }
    const MediaFilter s = SearchIndex::filterFor(q);
    m_filter.fts = s.fts;
    m_filter.smartFrom = s.smartFrom;
    m_filter.smartTo = s.smartTo;
    Q_EMIT filterChanged();
    reload();
}

void MediaGridModel::setOnlyId(qint64 id)
{
    if (id != m_filter.onlyId) {
        m_filter.onlyId = id;
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setBounds(double south, double west, double north, double east)
{
    m_filter.bounds = GeoBounds{south, west, north, east};
    Q_EMIT filterChanged();
    reload();
}

void MediaGridModel::clearBounds()
{
    if (m_filter.bounds) {
        m_filter.bounds.reset();
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::clearSearch()
{
    if (m_filter.fts || m_filter.smartFrom || m_filter.smartTo) {
        m_filter.fts.reset();
        m_filter.smartFrom.reset();
        m_filter.smartTo.reset();
        Q_EMIT filterChanged();
        reload();
    }
}

void MediaGridModel::setFolder(const QString &folder)
{
    if (folder != m_filter.folder) {
        m_filter.folder = folder;
        Q_EMIT filterChanged();
        reload();
    }
}

bool MediaGridModel::sameList(const QList<MediaRecord> &a, const QList<MediaRecord> &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (int i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].favorite != b[i].favorite || a[i].orientation != b[i].orientation || a[i].smartMs != b[i].smartMs
            || mediaStamp(a[i]) != mediaStamp(b[i])) {
            return false;
        }
    }
    return true;
}

void MediaGridModel::reload()
{
    if (m_loading) {
        m_reloadQueued = true;
        return;
    }
    m_loading = true;
    const SortMode mode = static_cast<SortMode>(m_sortMode);
    MediaFilter filter = m_filter;
    filter.favoritesOnly = m_favoritesOnly;
    auto *watcher = new QFutureWatcher<QList<MediaRecord>>(this);
    connect(watcher, &QFutureWatcher<QList<MediaRecord>>::finished, this, [this, watcher, mode] {
        const QList<MediaRecord> records = watcher->result();
        watcher->deleteLater();
        m_loading = false;
        if (m_reloadQueued) {
            m_reloadQueued = false;
            reload();
            return;
        }
        m_loadedSortMode = static_cast<int>(mode);
        apply(records);
    });
    watcher->setFuture(QtConcurrent::run([mode, filter] { return MediaRepository().list(mode, filter); }));
}

void MediaGridModel::apply(const QList<MediaRecord> &records)
{
    if (!sameList(records, m_records) || m_sortModeApplied != m_loadedSortMode) {
        beginResetModel();
        m_records = records;
        m_sortModeApplied = m_loadedSortMode;
        m_sections = buildSections(m_records, static_cast<SortMode>(m_sortModeApplied));
        QSet<qint64> ids;
        for (const MediaRecord &r : m_records) {
            ids.insert(r.id);
        }
        m_selected.intersect(ids);
        rebuildRows();
        endResetModel();
        rebuildJumpMarks();
        Q_EMIT selectionChanged();
    }
    Q_EMIT reloaded();
}

void MediaGridModel::rebuildRows()
{
    m_rows.clear();
    m_sectionRow.clear();
    for (int s = 0; s < m_sections.size(); ++s) {
        m_sectionRow.append(m_rows.size());
        m_rows.append({true, s});
        if (m_collapsed.contains(m_sections[s].label)) {
            continue;
        }
        for (int i = 0; i < m_sections[s].count; ++i) {
            m_rows.append({false, m_sections[s].firstIndex + i});
        }
    }
}

void MediaGridModel::rebuildJumpMarks()
{
    QVariantList marks;
    int lastYear = 0, lastMonth = 0;
    for (int s = 0; s < m_sections.size(); ++s) {
        QVariantMap mark;
        if (static_cast<SortMode>(m_sortModeApplied) == SortMode::Name) {
            mark = {{QStringLiteral("label"), m_sections[s].label}, {QStringLiteral("row"), m_sectionRow[s]}, {QStringLiteral("isYear"), false},
                    {QStringLiteral("section"), s}, {QStringLiteral("anchorMs"), m_sections[s].anchorMs}};
            marks.append(mark);
            continue;
        }
        const QDate d = QDateTime::fromMSecsSinceEpoch(m_sections[s].anchorMs).date();
        if (d.year() == lastYear && d.month() == lastMonth) {
            continue;
        }
        const bool newYear = d.year() != lastYear;
        lastYear = d.year();
        lastMonth = d.month();
        mark = {{QStringLiteral("label"), newYear ? QString::number(d.year()) : QLocale().monthName(d.month(), QLocale::ShortFormat)},
                {QStringLiteral("row"), m_sectionRow[s]},
                {QStringLiteral("isYear"), newYear},
                {QStringLiteral("section"), s},
                {QStringLiteral("anchorMs"), m_sections[s].anchorMs}};
        marks.append(mark);
    }
    m_jumpMarks = marks;
    Q_EMIT jumpMarksChanged();
}

void MediaGridModel::toggleSection(int sectionIndex)
{
    if (sectionIndex < 0 || sectionIndex >= m_sections.size()) {
        return;
    }
    const Section &s = m_sections[sectionIndex];
    const int headerRow = m_sectionRow[sectionIndex];
    if (m_collapsed.contains(s.label)) {
        m_collapsed.remove(s.label);
        beginInsertRows({}, headerRow + 1, headerRow + s.count);
        rebuildRows();
        endInsertRows();
    } else {
        m_collapsed.insert(s.label);
        beginRemoveRows({}, headerRow + 1, headerRow + s.count);
        rebuildRows();
        endRemoveRows();
    }
    const QModelIndex idx = index(headerRow);
    Q_EMIT dataChanged(idx, idx, {CollapsedRole});
    rebuildJumpMarks();
    Q_EMIT sectionToggled(sectionIndex);
}

int MediaGridModel::sectionMediaCount(int s) const
{
    return s >= 0 && s < m_sections.size() && !isSectionCollapsed(s) ? m_sections[s].count : 0;
}

int MediaGridModel::rowForSection(int sectionIndex) const
{
    return sectionIndex >= 0 && sectionIndex < m_sectionRow.size() ? m_sectionRow[sectionIndex] : -1;
}

int MediaGridModel::rowForMedia(qint64 id) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (!m_rows[i].header && m_records[m_rows[i].index].id == id) {
            return i;
        }
    }
    return -1;
}

qint64 MediaGridModel::mediaIdAt(int row) const
{
    return row >= 0 && row < m_rows.size() && !m_rows[row].header ? m_records[m_rows[row].index].id : 0;
}

int MediaGridModel::nextMediaRow(int row, int step) const
{
    for (int r = row + step; r >= 0 && r < m_rows.size(); r += step) {
        if (!m_rows[r].header) {
            return r;
        }
    }
    return -1;
}

void MediaGridModel::emitSelectionRoleChanged()
{
    if (!m_rows.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(m_rows.size() - 1), {SelectedRole});
    }
    Q_EMIT selectionChanged();
}

void MediaGridModel::select(int row, int modifiers)
{
    const qint64 id = mediaIdAt(row);
    if (id == 0) {
        return;
    }
    const bool ctrl = modifiers & Qt::ControlModifier;
    const bool shift = modifiers & Qt::ShiftModifier;
    const int anchorRow = shift && m_anchorId ? rowForMedia(m_anchorId) : -1;
    if (shift && anchorRow >= 0) {
        if (!ctrl) {
            m_selected.clear();
        }
        for (int r = qMin(anchorRow, row); r <= qMax(anchorRow, row); ++r) {
            if (const qint64 rid = mediaIdAt(r)) {
                m_selected.insert(rid);
            }
        }
    } else if (ctrl) {
        if (!m_selected.remove(id)) {
            m_selected.insert(id);
        }
        m_anchorId = id;
    } else {
        m_selected = {id};
        m_anchorId = id;
    }
    emitSelectionRoleChanged();
}

QList<qint64> MediaGridModel::selectedIds() const
{
    QList<qint64> ids;
    for (const MediaRecord &r : m_records) {
        if (m_selected.contains(r.id)) {
            ids.append(r.id);
        }
    }
    return ids;
}

void MediaGridModel::clearSelection()
{
    if (m_selected.isEmpty()) {
        return;
    }
    m_selected.clear();
    m_anchorId = 0;
    emitSelectionRoleChanged();
}

void MediaGridModel::selectIds(const QList<qint64> &ids, bool additive)
{
    if (!additive) {
        m_selected.clear();
    }
    for (qint64 id : ids) {
        m_selected.insert(id);
    }
    if (!ids.isEmpty()) {
        m_anchorId = ids.first();
    }
    emitSelectionRoleChanged();
}

QList<qint64> MediaGridModel::allMediaIds() const
{
    QList<qint64> ids;
    ids.reserve(m_records.size());
    for (const MediaRecord &r : m_records) {
        ids << r.id;
    }
    return ids;
}
