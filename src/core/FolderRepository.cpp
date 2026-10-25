#include "FolderRepository.h"

#include <QCollator>
#include <QSqlQuery>
#include <algorithm>

#include "Database.h"

QList<FolderInfo> FolderRepository::folders(const MediaFilter &filter) const
{
    QVariantMap binds;
    const QString where = MediaRepository::whereClause(filter, &binds);
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT folder, COUNT(*),"
                             " (SELECT m2.id FROM media m2 WHERE m2.folder = media.folder ORDER BY m2.smart_ms DESC, m2.id LIMIT 1)"
                             " FROM media %1 GROUP BY folder")
                  .arg(where));
    for (auto it = binds.cbegin(); it != binds.cend(); ++it) {
        q.bindValue(it.key(), it.value());
    }
    QList<FolderInfo> out;
    if (q.exec()) {
        while (q.next()) {
            FolderInfo f;
            f.path = q.value(0).toString();
            f.name = f.path.mid(f.path.lastIndexOf(QLatin1Char('/')) + 1);
            f.count = q.value(1).toInt();
            f.coverMediaId = q.value(2).toLongLong();
            out.append(f);
        }
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(out.begin(), out.end(), [&collator](const FolderInfo &a, const FolderInfo &b) {
        const int c = collator.compare(a.name, b.name);
        return c != 0 ? c < 0 : a.path < b.path;
    });
    return out;
}

int FolderRepository::countRecursive(const QString &path) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM media WHERE external = 0 AND (folder = :p OR substr(folder, 1, length(:p) + 1) = :p || '/')"));
    q.bindValue(QStringLiteral(":p"), path);
    return q.exec() && q.next() ? q.value(0).toInt() : 0;
}

QList<QPair<QString, int>> FolderRepository::folderCounts() const
{
    QList<QPair<QString, int>> out;
    QSqlQuery q(Database::connection());
    if (q.exec(QStringLiteral("SELECT folder, COUNT(*) FROM media WHERE external = 0 GROUP BY folder"))) {
        while (q.next()) {
            out.append({q.value(0).toString(), q.value(1).toInt()});
        }
    }
    return out;
}

QString FolderRepository::guessCameraFolder() const
{
    QSqlQuery q(Database::connection());
    if (q.exec(QStringLiteral("SELECT folder FROM media WHERE folder LIKE '%DCIM%' OR folder LIKE '%Camera%'"
                              " GROUP BY folder ORDER BY COUNT(*) DESC, folder LIMIT 1"))
        && q.next()) {
        return q.value(0).toString();
    }
    return {};
}
