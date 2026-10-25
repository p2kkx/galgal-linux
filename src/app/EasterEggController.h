#pragma once

#include <QObject>
#include <QVariantList>
#include <memory>

#include "KonamiDetector.h"
#include "ShuffleQueue.h"

// Little surprises of the phone app: lucky wheel (triple click on the title), day film (double click on a date
// header), shake pile (Konami code). The logic lives here, the effects in QML. No effect on any data.
class EasterEggController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)

public:
    explicit EasterEggController(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);

    // `count` distinct ids of `ids`, at random (all of them if there are fewer)
    Q_INVOKABLE QList<qint64> pickRandom(const QList<qint64> &ids, int count) const;
    // The photos of the local day of this picture, in the order they were taken
    Q_INVOKABLE QList<qint64> dayFilm(qint64 mediaId, const QStringList &excludedFolders = {}) const;
    Q_INVOKABLE void startShuffle(const QList<qint64> &ids);
    Q_INVOKABLE qint64 nextShuffled(); // 0 if nothing was started
    // true when this key completes the Konami code
    Q_INVOKABLE bool feedKey(int key);

Q_SIGNALS:
    void enabledChanged();

private:
    bool m_enabled = true;
    KonamiDetector m_konami;
    std::unique_ptr<ShuffleQueue> m_shuffle;
};
