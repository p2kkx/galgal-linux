#pragma once

#include <QObject>
#include <QVariantList>

#include "TagRepository.h"

// QML bridge for tags: the database changes at once, the files follow through the write queue.
class TagController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool writeToFiles READ writeToFiles WRITE setWriteToFiles NOTIFY writeToFilesChanged)
    Q_PROPERTY(int queuePending READ queuePending NOTIFY queueChanged)
    Q_PROPERTY(int queueParked READ queueParked NOTIFY queueChanged)

public:
    explicit TagController(QObject *parent = nullptr);

    bool writeToFiles() const { return m_writeToFiles; }
    void setWriteToFiles(bool on);

    int queuePending() const { return m_queuePending; }
    int queueParked() const { return m_queueParked; }
    // Fed by WriteQueue::progress: files still to write / files that could not be written
    void setQueueState(int pending, int parked);

    // `input` may hold several names separated by ';'.
    Q_INVOKABLE void addTags(const QList<qint64> &ids, const QString &input);
    // Removes the tag in both sources (a user cannot tell a manual from an automatic chip apart when clicking ×).
    Q_INVOKABLE void removeTag(const QList<qint64> &ids, const QString &name);
    Q_INVOKABLE void renameTag(const QString &from, const QString &to);
    Q_INVOKABLE void setColor(const QString &name, const QString &color);
    // {name, color, source (0 manual, 1 auto), confidence (1.0 for manual)} per tag
    Q_INVOKABLE QVariantList tagsOf(qint64 id) const;
    // {name, color, count, sampleMediaId} per tag, most frequent first; weak automatic tags below minConfidence do not count
    Q_INVOKABLE QVariantList tagCounts(double minConfidence) const;
    Q_INVOKABLE QStringList suggest(const QString &prefix) const;
    // false: the tags of this file live in the database only (format or setting)
    Q_INVOKABLE bool canWriteToFile(qint64 id) const;

Q_SIGNALS:
    void tagsChanged();
    void writeToFilesChanged();
    void queueChanged();

private:
    void queueFiles(const QList<qint64> &ids) const;
    void reindex(const QList<qint64> &ids) const; // keeps the search index in step

    TagRepository m_tags;
    bool m_writeToFiles = true;
    int m_queuePending = 0;
    int m_queueParked = 0;
};
