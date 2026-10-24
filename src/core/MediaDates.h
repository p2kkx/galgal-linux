#pragma once

#include <QDate>
#include <QString>
#include <optional>

// All values are epoch milliseconds; the local time zone applies where no offset is given.
namespace MediaDates {
std::optional<qint64> fromFileName(const QString &fileName, const QDate &today = QDate::currentDate());
std::optional<qint64> fromExif(const QString &value, const QString &offset);
qint64 smart(std::optional<qint64> exif, const QString &fileName, qint64 fileMtimeMs);
}
