#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

enum class TagSource { Manual = 0, Auto = 1 };

struct MediaTag {
    QString name, color;
    TagSource source = TagSource::Manual;
    std::optional<double> confidence;
    QString appVersion;
};

struct TagCount {
    QString name, color;
    int count = 0;
    qint64 sampleMediaId = 0;
};

class TagRepository
{
public:
    // Splits user input at ';', trims, drops empty names and case-insensitive duplicates (first spelling wins).
    static QStringList splitInput(const QString &input);

    QList<MediaTag> tagsOf(qint64 mediaId) const;
    void addManual(const QList<qint64> &mediaIds, const QString &name);
    void remove(const QList<qint64> &mediaIds, const QString &name, TagSource source = TagSource::Manual);
    void replaceManual(qint64 mediaId, const QStringList &names);
    void replaceAuto(qint64 mediaId, const QList<MediaTag> &tags);
    // Manual tags always count, auto tags from minConfidence on.
    QList<TagCount> counts(double minConfidence = 0) const;
    QStringList suggest(const QString &prefix, int limit = 10) const;
    // Merges into `to` if it exists; a medium with both keeps the stronger entry. Returns the affected media ids.
    QList<qint64> rename(const QString &from, const QString &to);
    void setColor(const QString &name, const QString &color);
    QList<qint64> mediaIdsWithTag(const QString &name) const;
    QStringList peopleOf(qint64 mediaId) const;
    void replacePeople(qint64 mediaId, const QStringList &names);
};
