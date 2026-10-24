#include "CollectionFile.h"

#include <KLocalizedString>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

constexpr auto kFormat = "galgal-collection";
constexpr int kVersion = 1;

QJsonValue stringOrNull(const QString &s)
{
    return s.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(s);
}

QString localKey(const QString &device, const QString &name, qint64 size)
{
    return QStringLiteral("local:%1:%2|%3").arg(device, name).arg(size);
}

QStringList segments(const QString &path)
{
    return path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
}

}

QString CollectionItem::key() const
{
    return path.isEmpty() ? localKey(localOnlyDevice, name, size) : path;
}

QString CollectionRemoved::key() const
{
    return path.isEmpty() ? localKey(device, name, size) : path;
}

QByteArray CollectionFile::toJson(const Collection &c)
{
    QJsonObject o{{QStringLiteral("format"), QString::fromLatin1(kFormat)}, {QStringLiteral("version"), kVersion}, {QStringLiteral("id"), c.id}};
    if (c.deleted) {
        o.insert(QStringLiteral("deleted"), true);
        o.insert(QStringLiteral("deletedAt"), c.deletedAt);
        return QJsonDocument(o).toJson(QJsonDocument::Indented);
    }
    o.insert(QStringLiteral("name"), c.name);
    o.insert(QStringLiteral("createdAt"), c.createdAt);
    o.insert(QStringLiteral("modifiedAt"), c.modifiedAt);
    o.insert(QStringLiteral("modifiedBy"), c.modifiedBy);
    QJsonArray items;
    for (const CollectionItem &i : c.items) {
        QJsonObject io{{QStringLiteral("path"), stringOrNull(i.path)},
                       {QStringLiteral("name"), i.name},
                       {QStringLiteral("size"), i.size},
                       {QStringLiteral("addedAt"), i.addedAt},
                       {QStringLiteral("localOnly"), i.localOnlyDevice.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(QJsonObject{{QStringLiteral("device"), i.localOnlyDevice}})}};
        if (!i.takenAt.isEmpty()) {
            io.insert(QStringLiteral("takenAt"), i.takenAt);
        }
        items.append(io);
    }
    o.insert(QStringLiteral("items"), items);
    QJsonArray removed;
    for (const CollectionRemoved &r : c.removed) {
        QJsonObject ro{{QStringLiteral("path"), stringOrNull(r.path)}, {QStringLiteral("removedAt"), r.removedAt}};
        if (r.path.isEmpty()) {
            ro.insert(QStringLiteral("name"), r.name);
            ro.insert(QStringLiteral("size"), r.size);
            ro.insert(QStringLiteral("device"), r.device);
        }
        removed.append(ro);
    }
    o.insert(QStringLiteral("removed"), removed);
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

std::optional<Collection> CollectionFile::fromJson(const QByteArray &json, QString *error)
{
    const auto fail = [error](const QString &message) -> std::optional<Collection> {
        if (error) {
            *error = message;
        }
        return std::nullopt;
    };
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(i18n("The album file is not valid JSON."));
    }
    const QJsonObject o = doc.object();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String(kFormat)) {
        return fail(i18n("This is not a galgal album file."));
    }
    if (o.value(QStringLiteral("version")).toInt() > kVersion) {
        return fail(i18n("The album file was written by a newer version of galgal."));
    }
    Collection c;
    c.id = o.value(QStringLiteral("id")).toString();
    if (c.id.isEmpty()) {
        return fail(i18n("The album file has no id."));
    }
    c.deleted = o.value(QStringLiteral("deleted")).toBool();
    c.deletedAt = o.value(QStringLiteral("deletedAt")).toString();
    c.name = o.value(QStringLiteral("name")).toString();
    c.createdAt = o.value(QStringLiteral("createdAt")).toString();
    c.modifiedAt = o.value(QStringLiteral("modifiedAt")).toString();
    c.modifiedBy = o.value(QStringLiteral("modifiedBy")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("items")).toArray()) {
        const QJsonObject io = v.toObject();
        CollectionItem i;
        i.path = io.value(QStringLiteral("path")).toString();
        i.name = io.value(QStringLiteral("name")).toString();
        i.size = io.value(QStringLiteral("size")).toVariant().toLongLong();
        i.takenAt = io.value(QStringLiteral("takenAt")).toString();
        i.addedAt = io.value(QStringLiteral("addedAt")).toString();
        i.localOnlyDevice = io.value(QStringLiteral("localOnly")).toObject().value(QStringLiteral("device")).toString();
        c.items.append(i);
    }
    for (const QJsonValue &v : o.value(QStringLiteral("removed")).toArray()) {
        const QJsonObject ro = v.toObject();
        CollectionRemoved r;
        r.path = ro.value(QStringLiteral("path")).toString();
        r.name = ro.value(QStringLiteral("name")).toString();
        r.device = ro.value(QStringLiteral("device")).toString();
        r.size = ro.value(QStringLiteral("size")).toVariant().toLongLong();
        r.removedAt = ro.value(QStringLiteral("removedAt")).toString();
        c.removed.append(r);
    }
    return c;
}

QString CollectionFile::fileName(const QString &albumName)
{
    QString s;
    for (const QChar ch : albumName) {
        const bool bad = ch.unicode() < 0x20 || QStringLiteral("/\\:*?\"<>|").contains(ch);
        s.append(bad ? QLatin1Char('_') : ch);
    }
    s = s.trimmed();
    while (s.startsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char('.'))) {
        s = s.startsWith(QLatin1Char('.')) ? s.mid(1) : s.chopped(1);
        s = s.trimmed();
    }
    // at most 120 code points, never cutting a surrogate pair
    const QList<uint> points = s.toUcs4();
    if (points.size() > 120) {
        s = QString::fromUcs4(reinterpret_cast<const char32_t *>(points.constData()), 120).trimmed();
    }
    if (s.isEmpty()) {
        s = QStringLiteral("Album");
    }
    return s + QStringLiteral(".galgal.json");
}

QString CollectionFile::relativePath(const QString &collectionsDir, const QString &remoteFile)
{
    const QStringList dir = segments(collectionsDir);
    const QStringList file = segments(remoteFile);
    int common = 0;
    while (common < dir.size() && common < file.size() - 1 && dir[common] == file[common]) {
        ++common;
    }
    QStringList parts;
    for (int i = common; i < dir.size(); ++i) {
        parts << QStringLiteral("..");
    }
    parts += file.mid(common);
    return parts.join(QLatin1Char('/'));
}

QString CollectionFile::resolvePath(const QString &collectionsDir, const QString &relative)
{
    QStringList out = relative.startsWith(QLatin1Char('/')) ? QStringList() : segments(collectionsDir);
    for (const QString &seg : segments(relative)) {
        if (seg == QLatin1String("..")) {
            if (!out.isEmpty()) {
                out.removeLast();
            }
        } else if (seg != QLatin1String(".")) {
            out << seg;
        }
    }
    return QLatin1Char('/') + out.join(QLatin1Char('/'));
}

CollectionFile::Match CollectionFile::match(const CollectionItem &item, const QString &collectionsDir, const MediaIndexView &index, const QString &thisDevice)
{
    if (!item.localOnlyDevice.isEmpty()) {
        if (item.localOnlyDevice != thisDevice) {
            return {MatchKind::None, 0}; // lives on another device only
        }
        const QList<MediaCandidate> rows = index.byNameSize(item.name, item.size);
        QList<MediaCandidate> local;
        for (const MediaCandidate &r : rows) {
            if (r.source == 0) {
                local << r;
            }
        }
        if (local.size() == 1) {
            return {MatchKind::ByNameSize, local[0].id};
        }
        return {local.isEmpty() ? MatchKind::None : MatchKind::Ambiguous, 0};
    }
    if (!item.path.isEmpty()) {
        const QList<MediaCandidate> byPath = index.byRemotePath(resolvePath(collectionsDir, item.path));
        if (byPath.size() == 1) {
            return {byPath[0].source == 2 ? MatchKind::ByLink : MatchKind::ByPath, byPath[0].id};
        }
        if (byPath.size() > 1) {
            return {MatchKind::Ambiguous, 0};
        }
    }
    const QList<MediaCandidate> rows = index.byNameSize(item.name, item.size);
    if (rows.size() == 1) {
        return {MatchKind::ByNameSize, rows[0].id};
    }
    if (rows.size() > 1) {
        if (!item.takenAt.isEmpty()) {
            QList<MediaCandidate> same;
            for (const MediaCandidate &r : rows) {
                if (r.takenAt == item.takenAt) {
                    same << r;
                }
            }
            if (same.size() == 1) {
                return {MatchKind::ByNameSizeDate, same[0].id};
            }
        }
        return {MatchKind::Ambiguous, 0};
    }
    return {MatchKind::None, 0};
}

QString CollectionFile::healedPath(const CollectionItem &item, const Match &m, const QString &collectionsDir, const MediaIndexView &index)
{
    if ((m.kind != MatchKind::ByNameSize && m.kind != MatchKind::ByNameSizeDate) || m.mediaId == 0 || !item.localOnlyDevice.isEmpty()) {
        return {};
    }
    for (const MediaCandidate &r : index.byNameSize(item.name, item.size)) {
        if (r.id == m.mediaId && !r.remotePath.isEmpty()) {
            const QString healed = relativePath(collectionsDir, r.remotePath);
            return healed == item.path ? QString() : healed;
        }
    }
    return {};
}
