#pragma once

#include <QFutureWatcher>
#include <QObject>

// Keeps the search index complete in the background (after scans, on demand) without blocking the window.
class SearchController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool indexing READ indexing NOTIFY indexingChanged)

public:
    explicit SearchController(QObject *parent = nullptr);
    ~SearchController() override;

    bool indexing() const { return m_indexing; }
    void setMinConfidence(double c) { m_minConfidence = c; }

    Q_INVOKABLE void sync();    // index what is missing
    Q_INVOKABLE void rebuild(); // from scratch (settings button)

Q_SIGNALS:
    void indexingChanged();
    void indexed();

private:
    void run(bool all);

    QFutureWatcher<void> m_watcher;
    bool m_indexing = false;
    bool m_again = false;
    double m_minConfidence = 0.5;
};
