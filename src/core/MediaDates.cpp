#include "MediaDates.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>

namespace MediaDates {

std::optional<qint64> fromFileName(const QString &fileName, const QDate &today)
{
    static const QRegularExpression re(
        QStringLiteral(R"((?<!\d)((?:19|20)\d{2})([-_.]?)(\d{2})\2(\d{2})(?:[-_ T.]?(\d{2})[-_.:]?(\d{2})(?:[-_.:]?(\d{2}))?)?)"));
    const QDate limit = today.addDays(1);
    auto it = re.globalMatch(fileName);
    while (it.hasNext()) {
        const auto m = it.next();
        const QDate date(m.captured(1).toInt(), m.captured(3).toInt(), m.captured(4).toInt());
        if (!date.isValid() || date > limit) {
            continue;
        }
        QTime time(0, 0, 0);
        if (!m.captured(5).isEmpty()) {
            const QTime t(m.captured(5).toInt(), m.captured(6).toInt(), m.captured(7).toInt());
            if (t.isValid()) {
                time = t;
            }
        }
        return QDateTime(date, time).toMSecsSinceEpoch();
    }
    return std::nullopt;
}

std::optional<qint64> fromExif(const QString &value, const QString &offset)
{
    QDateTime dt = QDateTime::fromString(value.trimmed(), QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    if (!dt.isValid()) {
        return std::nullopt;
    }
    if (!offset.isEmpty()) {
        const QDateTime withOffset = QDateTime::fromString(value.trimmed() + offset.trimmed(), QStringLiteral("yyyy:MM:dd HH:mm:ssttt"));
        if (withOffset.isValid()) {
            dt = withOffset;
        }
    }
    return dt.toMSecsSinceEpoch();
}

qint64 smart(std::optional<qint64> exif, const QString &fileName, qint64 fileMtimeMs)
{
    if (exif) {
        return *exif;
    }
    if (const auto fromName = fromFileName(fileName)) {
        return *fromName;
    }
    return fileMtimeMs;
}

}
