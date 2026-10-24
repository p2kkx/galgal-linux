#include "TesseractOcr.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

#ifdef GALGAL_HAS_TESSERACT
#include <tesseract/baseapi.h>
#endif

#ifdef GALGAL_HAS_TESSERACT
namespace {

// Only the wanted languages that are really installed (an absent one would make Tesseract fail and print errors).
QString installedLanguages(const QString &wanted)
{
    QStringList dirs;
    if (qEnvironmentVariableIsSet("TESSDATA_PREFIX")) {
        dirs << qEnvironmentVariable("TESSDATA_PREFIX");
    }
    for (const QString &base : {QStringLiteral("/usr/share/tesseract-ocr"), QStringLiteral("/usr/share")}) {
        for (const QString &sub : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            dirs << base + QLatin1Char('/') + sub + QStringLiteral("/tessdata");
        }
        dirs << base + QStringLiteral("/tessdata");
    }
    QStringList out;
    for (const QString &lang : wanted.split(QLatin1Char('+'), Qt::SkipEmptyParts)) {
        for (const QString &d : std::as_const(dirs)) {
            if (QFileInfo::exists(d + QLatin1Char('/') + lang + QStringLiteral(".traineddata"))) {
                out << lang;
                break;
            }
        }
    }
    return out.join(QLatin1Char('+'));
}

class TesseractOcr : public OcrEngine
{
public:
    bool init(const QString &languages) { return m_api.Init(nullptr, languages.toUtf8().constData()) == 0; }
    QString recognize(const QImage &image) override
    {
        if (image.isNull()) {
            return {};
        }
        const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
        m_api.SetImage(gray.constBits(), gray.width(), gray.height(), 1, int(gray.bytesPerLine()));
        char *raw = m_api.GetUTF8Text();
        const QString text = raw ? QString::fromUtf8(raw).simplified() : QString();
        delete[] raw;
        return text;
    }

private:
    tesseract::TessBaseAPI m_api;
};
}
#endif

std::unique_ptr<OcrEngine> createOcrEngine(const QString &languages)
{
#ifdef GALGAL_HAS_TESSERACT
    const QString usable = installedLanguages(languages);
    if (usable.isEmpty()) {
        return nullptr;
    }
    auto e = std::make_unique<TesseractOcr>();
    if (e->init(usable)) {
        return e;
    }
#else
    Q_UNUSED(languages)
#endif
    return nullptr;
}
