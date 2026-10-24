#include "SearchController.h"

#include <QtConcurrent>

#include "SearchIndex.h"

SearchController::SearchController(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<void>::finished, this, [this] {
        m_indexing = false;
        Q_EMIT indexingChanged();
        Q_EMIT indexed();
        if (m_again) {
            m_again = false;
            sync();
        }
    });
}

SearchController::~SearchController()
{
    m_watcher.waitForFinished();
}

void SearchController::sync()
{
    run(false);
}

void SearchController::rebuild()
{
    run(true);
}

void SearchController::run(bool all)
{
    if (m_indexing) {
        m_again = true; // something changed meanwhile: look again afterwards
        return;
    }
    m_indexing = true;
    Q_EMIT indexingChanged();
    const double conf = m_minConfidence;
    m_watcher.setFuture(QtConcurrent::run([all, conf] {
        SearchIndex index(conf);
        if (all) {
            index.reindexAll();
        } else {
            index.syncMissing();
        }
    }));
}
