#include "EasterEggController.h"

#include <QDateTime>
#include <algorithm>
#include <random>

#include "MediaRepository.h"

EasterEggController::EasterEggController(QObject *parent)
    : QObject(parent)
{
}

void EasterEggController::setEnabled(bool on)
{
    if (m_enabled != on) {
        m_enabled = on;
        Q_EMIT enabledChanged();
    }
}

QList<qint64> EasterEggController::pickRandom(const QList<qint64> &ids, int count) const
{
    if (!m_enabled || count <= 0) {
        return {};
    }
    QList<qint64> pool = ids;
    static std::mt19937 rng{std::random_device{}()};
    std::shuffle(pool.begin(), pool.end(), rng);
    return pool.mid(0, count);
}

QList<qint64> EasterEggController::dayFilm(qint64 mediaId, const QStringList &excludedFolders) const
{
    if (!m_enabled) {
        return {};
    }
    const auto row = MediaRepository().get(mediaId);
    if (!row) {
        return {};
    }
    const QDate day = QDateTime::fromMSecsSinceEpoch(row->smartMs).date();
    MediaFilter filter;
    filter.type = MediaType::Photo;
    filter.smartFrom = day.startOfDay().toMSecsSinceEpoch();
    filter.smartTo = day.endOfDay().toMSecsSinceEpoch();
    QList<qint64> ids;
    filter.excludedFolders = excludedFolders;
    for (const MediaRecord &r : MediaRepository().list(SortMode::Smart, filter)) {
        if (r.folder.contains(QStringLiteral("/."))) {
            continue; // hidden folders stay hidden
        }
        ids.prepend(r.id); // the list is newest first: the film runs from morning to night
    }
    return ids;
}

void EasterEggController::startShuffle(const QList<qint64> &ids)
{
    m_shuffle = std::make_unique<ShuffleQueue>(ids);
}

qint64 EasterEggController::nextShuffled()
{
    return m_shuffle ? m_shuffle->next() : 0;
}

bool EasterEggController::feedKey(int key)
{
    return m_enabled && m_konami.feed(key);
}
