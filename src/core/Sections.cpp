#include "Sections.h"

#include <KLocalizedString>
#include <QDateTime>
#include <QLocale>

qint64 sectionDateMs(const MediaRecord &r, SortMode mode)
{
    switch (mode) {
    case SortMode::ExifTaken:
        return r.exifTakenMs.value_or(r.smartMs);
    case SortMode::FileCreated:
        return r.birthMs;
    case SortMode::FileModified:
        return r.mtimeMs;
    case SortMode::Smart:
    case SortMode::Name:
        break;
    }
    return r.smartMs;
}

namespace {

QString dateLabel(const QDate &date, const QDate &today)
{
    const qint64 age = date.daysTo(today);
    if (age <= 0) {
        return i18n("Today");
    }
    if (age == 1) {
        return i18n("Yesterday");
    }
    if (age <= 30) {
        return QLocale().toString(date, QStringLiteral("dddd, d. MMMM yyyy"));
    }
    return QLocale().toString(date, QStringLiteral("MMMM yyyy"));
}

QString initialLabel(const QString &name)
{
    if (!name.isEmpty() && name.at(0).isLetter()) {
        return name.left(1).toUpper();
    }
    return QStringLiteral("#");
}

}

QList<Section> buildSections(const QList<MediaRecord> &records, SortMode mode, const QDate &today)
{
    QList<Section> sections;
    for (int i = 0; i < records.size(); ++i) {
        const MediaRecord &r = records[i];
        const qint64 ms = sectionDateMs(r, mode);
        const QString label = mode == SortMode::Name ? initialLabel(r.name)
                                                       : dateLabel(QDateTime::fromMSecsSinceEpoch(ms).date(), today);
        if (sections.isEmpty() || sections.last().label != label) {
            sections.append({label, i, 0, ms});
        }
        ++sections.last().count;
    }
    return sections;
}
