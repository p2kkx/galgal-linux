#include "XmpTags.h"

#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <atomic>
#include <cstdio>
#include <exiv2/exiv2.hpp>
#include <mutex>

#include "FileTimes.h"

namespace {

std::atomic_int s_readCount{0};

void registerNamespace()
{
    static std::once_flag once;
    std::call_once(once, [] { Exiv2::XmpProperties::registerNs("https://galgal.app/xmp/1.0/", "galgal"); });
}

QString str(const std::string &s)
{
    return QString::fromStdString(s);
}

struct RawTag {
    QString label, confidence, appVersion;
};

// Struct fields come as separate keys "Xmp.galgal.Tags[<n>]/galgal:<Field>".
QMap<int, RawTag> rawTags(const Exiv2::XmpData &xmp)
{
    static const QRegularExpression re(QStringLiteral("^Xmp\\.galgal\\.Tags\\[(\\d+)\\]/galgal:(\\w+)$"));
    QMap<int, RawTag> out;
    for (const auto &d : xmp) {
        const auto m = re.match(str(d.key()));
        if (!m.hasMatch()) {
            continue;
        }
        RawTag &t = out[m.captured(1).toInt()];
        const QString field = m.captured(2);
        if (field == QLatin1String("Label")) {
            t.label = str(d.toString());
        } else if (field == QLatin1String("Confidence")) {
            t.confidence = str(d.toString());
        } else if (field == QLatin1String("AppVersion")) {
            t.appVersion = str(d.toString());
        }
    }
    return out;
}

QList<XmpGalgalTag> galgalTags(const Exiv2::XmpData &xmp)
{
    QList<XmpGalgalTag> out;
    for (const RawTag &r : rawTags(xmp)) {
        if (r.label.isEmpty()) {
            continue;
        }
        XmpGalgalTag t;
        t.label = r.label;
        bool ok = false;
        const double c = r.confidence.toDouble(&ok);
        if (ok) {
            t.confidence = c;
        }
        t.appVersion = r.appVersion;
        out << t;
    }
    return out;
}

QStringList faceNames(const Exiv2::XmpData &xmp)
{
    static const QRegularExpression re(QStringLiteral("^Xmp\\.mwg-rs\\.Regions/mwg-rs:RegionList\\[(\\d+)\\]/mwg-rs:(Name|Type)$"));
    QMap<int, QPair<QString, QString>> regions; // index -> (name, type)
    for (const auto &d : xmp) {
        const auto m = re.match(str(d.key()));
        if (!m.hasMatch()) {
            continue;
        }
        auto &r = regions[m.captured(1).toInt()];
        (m.captured(2) == QLatin1String("Name") ? r.first : r.second) = str(d.toString());
    }
    QStringList out;
    for (const auto &r : regions) {
        if (r.second == QLatin1String("Face") && !r.first.trimmed().isEmpty()) {
            out << r.first;
        }
    }
    return out;
}

void eraseKeysWithPrefix(Exiv2::XmpData &xmp, const std::string &prefix)
{
    for (auto it = xmp.begin(); it != xmp.end();) {
        it = it->key().compare(0, prefix.size(), prefix) == 0 ? xmp.erase(it) : std::next(it);
    }
}

void addBag(Exiv2::XmpData &xmp, const char *key, const QStringList &items)
{
    Exiv2::Value::UniquePtr bag = Exiv2::Value::create(Exiv2::xmpBag);
    for (const QString &i : items) {
        bag->read(i.toStdString());
    }
    xmp.add(Exiv2::XmpKey(key), bag.get());
}

}

bool XmpTags::supportsWriting(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    return s == QLatin1String("jpg") || s == QLatin1String("jpeg") || s == QLatin1String("png") || s == QLatin1String("webp")
        || s == QLatin1String("tif") || s == QLatin1String("tiff");
}

int XmpTags::readCount()
{
    return s_readCount.load();
}

XmpTagData XmpTags::read(const QString &path)
{
    ++s_readCount;
    registerNamespace();
    XmpTagData out;
    try {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        const Exiv2::XmpData &xmp = image->xmpData();
        const auto subject = xmp.findKey(Exiv2::XmpKey("Xmp.dc.subject"));
        if (subject != xmp.end()) {
            for (size_t i = 0; i < subject->count(); ++i) {
                const QString s = str(subject->toString(i)).trimmed();
                if (!s.isEmpty()) {
                    out.subjects << s;
                }
            }
        }
        out.galgalTags = galgalTags(xmp);
        out.faceNames = faceNames(xmp);
    } catch (const std::exception &) {
        XmpTagData failed;
        failed.ok = false;
        return failed;
    }
    return out;
}

QStringList XmpTags::manualTags(const XmpTagData &data)
{
    QStringList out;
    QSet<QString> seen;
    auto add = [&](const QString &name) {
        if (!seen.contains(name.toCaseFolded())) {
            seen.insert(name.toCaseFolded());
            out << name;
        }
    };
    for (const QString &s : data.subjects) {
        add(s);
    }
    for (const auto &t : data.galgalTags) {
        if (!t.confidence) {
            add(t.label);
        }
    }
    return out;
}

XmpWriteResult XmpTags::writeManual(const QString &path, const QStringList &manual, const QString &appVersion,
                                    const std::optional<QStringList> &keepAuto)
{
    if (!supportsWriting(path)) {
        return XmpWriteResult::Unsupported;
    }
    const QFileInfo info(path);
    if (!info.exists()) {
        return XmpWriteResult::Failed;
    }
    const QString target = info.canonicalFilePath(); // a symlink is replaced by content, not by a file
    const QFileInfo targetInfo(target);
    if (!targetInfo.isWritable() || !QFileInfo(targetInfo.absolutePath()).isWritable()) {
        return XmpWriteResult::ReadOnly;
    }
    registerNamespace();
    const auto times = FileTimes::save(target);
    if (!times) {
        return XmpWriteResult::Failed;
    }
    const QString tmp = targetInfo.absolutePath() + QStringLiteral("/.") + targetInfo.completeBaseName() + QStringLiteral(".galgal-xmp.")
        + targetInfo.suffix();
    QFile::remove(tmp);
    if (!QFile::copy(target, tmp)) {
        return XmpWriteResult::Failed;
    }
    try {
        auto image = Exiv2::ImageFactory::open(tmp.toStdString());
        image->readMetadata();
        Exiv2::XmpData &xmp = image->xmpData();

        QList<XmpGalgalTag> entries;
        for (const XmpGalgalTag &t : galgalTags(xmp)) {
            if (t.confidence && (!keepAuto || keepAuto->contains(t.label, Qt::CaseInsensitive))) {
                entries << t;
            }
        }
        for (const QString &name : manual) {
            entries.prepend({name, std::nullopt, appVersion});
        }
        // prepend reversed the manual names: restore their order in front of the AUTO ones
        std::reverse(entries.begin(), entries.begin() + manual.size());

        eraseKeysWithPrefix(xmp, "Xmp.dc.subject");
        eraseKeysWithPrefix(xmp, "Xmp.galgal.Tags");
        if (!manual.isEmpty()) {
            addBag(xmp, "Xmp.dc.subject", manual);
        }
        if (!entries.isEmpty()) {
            addBag(xmp, "Xmp.galgal.Tags", {});
            int n = 0;
            for (const XmpGalgalTag &t : entries) {
                const std::string base = "Xmp.galgal.Tags[" + std::to_string(++n) + "]/galgal:";
                xmp[base + "Label"] = t.label.toStdString();
                if (t.confidence) {
                    xmp[base + "Confidence"] = QByteArray::number(*t.confidence, 'g', 10).toStdString();
                }
                if (!t.appVersion.isEmpty()) {
                    xmp[base + "AppVersion"] = t.appVersion.toStdString();
                }
            }
        }
        image->writeMetadata();
    } catch (const std::exception &) {
        QFile::remove(tmp);
        return XmpWriteResult::Failed;
    }
    QFile::setPermissions(tmp, QFile::permissions(target));
    if (std::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData()) != 0) {
        QFile::remove(tmp);
        return XmpWriteResult::Failed;
    }
    FileTimes::restore(target, *times);
    return XmpWriteResult::Ok;
}
