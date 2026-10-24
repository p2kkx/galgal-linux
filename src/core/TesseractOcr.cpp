#include "TesseractOcr.h"

#ifdef GALGAL_HAS_TESSERACT
#include <tesseract/baseapi.h>
#endif

#ifdef GALGAL_HAS_TESSERACT
namespace {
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
    auto e = std::make_unique<TesseractOcr>();
    if (e->init(languages)) {
        return e;
    }
#else
    Q_UNUSED(languages)
#endif
    return nullptr;
}
