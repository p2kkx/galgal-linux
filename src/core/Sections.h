#pragma once

#include <QDate>
#include <QList>
#include <QString>

#include "MediaRepository.h"

struct Section {
    QString label;
    int firstIndex = 0; // index of the first record of the section
    int count = 0;
    qint64 anchorMs = 0; // date of the first record
};

// Date used for grouping, depending on the sort mode.
qint64 sectionDateMs(const MediaRecord &record, SortMode mode);

// Groups already sorted records into consecutive sections:
// Today, Yesterday, one per day for the last 30 days, then one per month; initials for name sorting.
QList<Section> buildSections(const QList<MediaRecord> &records, SortMode mode, const QDate &today = QDate::currentDate());
