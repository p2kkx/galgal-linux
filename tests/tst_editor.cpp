#include <QFile>
#include <QImage>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include "ImageEditor.h"

static QImage gradient(int w = 200, int h = 100)
{
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            img.setPixel(x, y, qRgb(x * 255 / (w - 1), y * 255 / (h - 1), (x + y) % 256));
        }
    }
    return img;
}

static quint32 crc32(const QByteArray &data)
{
    quint32 crc = 0xffffffffu;
    for (const char c : data) {
        crc ^= static_cast<quint8>(c);
        for (int k = 0; k < 8; ++k) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
        }
    }
    return ~crc;
}

static QByteArray be32(quint32 v)
{
    QByteArray b;
    for (int shift : {24, 16, 8, 0}) {
        b.append(char((v >> shift) & 0xff));
    }
    return b;
}

class tst_Editor : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

private Q_SLOTS:
    void cropAndRotateDimensions()
    {
        ImageEditor ed(QImage(600, 400, QImage::Format_ARGB32));
        EditState s;
        s.crop = QRect(100, 100, 100, 50);
        s.rotation = 90;
        ed.commit(s);
        const QImage out = ed.render();
        QCOMPARE(out.width(), 50);
        QCOMPARE(out.height(), 100);
        s.rotation = 0;
        ed.commit(s);
        QCOMPARE(ed.render().size(), QSize(100, 50));
        s.crop = QRect(550, 350, 500, 500); // sticks out: clipped to the image
        ed.commit(s);
        QCOMPARE(ed.render().size(), QSize(50, 50));
    }
    void brightnessRaisesPixel()
    {
        QImage img(10, 10, QImage::Format_ARGB32);
        img.fill(qRgb(100, 100, 100));
        ImageEditor ed(img);
        EditState s;
        s.brightness = 0.2; // phone app: +20 % of 128
        ed.commit(s);
        const QRgb p = ed.render().pixel(5, 5);
        QVERIFY(qAbs(qRed(p) - 126) <= 2);
        QCOMPARE(qRed(p), qGreen(p));
        QCOMPARE(qRed(p), qBlue(p));
        s.brightness = 1;
        ed.commit(s);
        QCOMPARE(qRed(ed.render().pixel(5, 5)), 228);
        s.brightness = -1;
        ed.commit(s);
        QCOMPARE(qRed(ed.render().pixel(5, 5)), 0);
    }
    void contrastAndSaturation()
    {
        QImage img(4, 4, QImage::Format_ARGB32);
        img.fill(qRgb(200, 100, 50));
        ImageEditor ed(img);
        EditState s;
        s.saturation = -1; // factor 0: grey
        ed.commit(s);
        const QRgb g = ed.render().pixel(1, 1);
        QCOMPARE(qRed(g), qGreen(g));
        QCOMPARE(qGreen(g), qBlue(g));
        s.saturation = 0;
        s.contrast = 0.5; // 200 -> 1.5*200 - 64
        ed.commit(s);
        QVERIFY(qAbs(qRed(ed.render().pixel(1, 1)) - 236) <= 1);
    }
    void blackWhiteGivesEqualChannels()
    {
        ImageEditor ed(gradient());
        EditState s;
        s.preset = EditPreset::BlackWhite;
        ed.commit(s);
        const QImage out = ed.render();
        for (const QPoint p : {QPoint(3, 4), QPoint(100, 50), QPoint(199, 99)}) {
            const QRgb c = out.pixel(p);
            QCOMPARE(qRed(c), qGreen(c));
            QCOMPARE(qGreen(c), qBlue(c));
        }
    }
    void pixelateMakesBlocksUniform()
    {
        const QImage src = gradient();
        ImageEditor ed(src);
        EditState s;
        s.pixelate = {QRect(16, 8, 40, 40)};
        ed.commit(s);
        const QImage out = ed.render();
        // blocks of 8 px, aligned to the rectangle's corner
        for (int by = 0; by < 5; ++by) {
            for (int bx = 0; bx < 5; ++bx) {
                const QRgb ref = out.pixel(16 + bx * 8, 8 + by * 8);
                for (int y = 0; y < 8; ++y) {
                    for (int x = 0; x < 8; ++x) {
                        QCOMPARE(out.pixel(16 + bx * 8 + x, 8 + by * 8 + y), ref);
                    }
                }
            }
        }
        QVERIFY(out.pixel(16, 8) != out.pixel(24, 8)); // neighbouring blocks differ on a gradient
        // outside the rectangle nothing changed
        QCOMPARE(out.pixel(15, 8), src.pixel(15, 8));
        QCOMPARE(out.pixel(56, 8), src.pixel(56, 8));
        QCOMPARE(out.pixel(16, 48), src.pixel(16, 48));
        QCOMPARE(out.pixel(100, 90), src.pixel(100, 90));
    }
    void strokeDrawsExactColorAfterAdjustments()
    {
        QImage img(100, 100, QImage::Format_ARGB32);
        img.fill(qRgb(120, 120, 120));
        ImageEditor ed(img);
        EditState s;
        s.preset = EditPreset::Sepia;
        s.brightness = 0.3;
        s.strokes = {{QColor("#ff0000"), 10, {QPointF(10, 50), QPointF(90, 50)}}};
        ed.commit(s);
        const QImage out = ed.render();
        QCOMPARE(out.pixel(50, 50), qRgb(255, 0, 0));
        QVERIFY(out.pixel(50, 80) != qRgb(120, 120, 120)); // the rest is graded
    }
    void orderIsFixed()
    {
        const QImage src = gradient();
        ImageEditor ed(src);
        EditState s;
        s.pixelate = {QRect(0, 0, 40, 40)};
        s.preset = EditPreset::Sepia;
        s.strokes = {{QColor("#00ff00"), 4, {QPointF(60, 60), QPointF(61, 60)}}};
        s.crop = QRect(20, 20, 100, 60);
        s.rotation = 90;
        ed.commit(s);
        const QImage out = ed.render();
        QCOMPARE(out.size(), QSize(60, 100));
        // crop first moves source (x, y) to (x-20, y-20); rotating clockwise maps (x, y) to (H-1-y, x)
        const auto at = [&](int sx, int sy) { return out.pixel(60 - 1 - (sy - 20), sx - 20); };
        // block [24,32) x [24,32) of the pixelated rectangle is uniform and sepia toned (r >= g >= b)
        const QRgb block = at(24, 24);
        QCOMPARE(at(31, 31), block);
        QCOMPARE(at(27, 29), block);
        QVERIFY(qRed(block) >= qGreen(block) && qGreen(block) >= qBlue(block));
        QVERIFY(at(32, 24) != block);
        // stroke drawn in source coordinates, untouched by the preset
        QCOMPARE(at(60, 60), qRgb(0, 255, 0));
    }
    void undoRedoStack()
    {
        ImageEditor ed(gradient(20, 20));
        QVERIFY(!ed.canUndo() && !ed.canRedo());
        EditState a, b, c;
        a.rotation = 90;
        b.rotation = 180;
        c.rotation = 270;
        ed.commit(a);
        ed.commit(a); // same state: no step
        ed.commit(b);
        QCOMPARE(ed.state().rotation, 180);
        ed.undo();
        QCOMPARE(ed.state().rotation, 90);
        QVERIFY(ed.canRedo());
        ed.redo();
        QCOMPARE(ed.state().rotation, 180);
        ed.undo();
        ed.commit(c); // commit after undo drops redo
        QVERIFY(!ed.canRedo());
        ed.undo();
        QCOMPARE(ed.state().rotation, 90);
        ed.undo();
        QCOMPARE(ed.state().rotation, 0);
        QVERIFY(!ed.canUndo());
        ed.undo(); // harmless
        QCOMPARE(ed.state().rotation, 0);
    }
    void amendReplacesTheLastStepAndRenderStateDoesNotCommit()
    {
        ImageEditor ed(gradient(40, 40));
        EditState a;
        a.brightness = 0.1;
        ed.commit(a);
        EditState b = a;
        b.brightness = 0.2;
        ed.commit(b); // first tick of a gesture is a step ...
        b.brightness = 0.5;
        ed.amend(b);  // ... the following ticks only change it
        b.brightness = 0.7;
        ed.amend(b);
        QCOMPARE(ed.state().brightness, 0.7);
        ed.undo();
        QCOMPARE(ed.state().brightness, 0.1);
        ed.undo();
        QCOMPARE(ed.state().brightness, 0.0);
        QVERIFY(!ed.canUndo());
        ed.amend(a); // nothing to amend on the initial state: becomes a normal step
        QVERIFY(ed.canUndo());
        // preview of a state that is not committed
        EditState tmp;
        tmp.crop = QRect(0, 0, 10, 10);
        QCOMPARE(ed.renderState(tmp, 0).size(), QSize(10, 10));
        QCOMPARE(ed.state().crop, QRect());
    }
    void renderDownscalesWithMaxEdge()
    {
        ImageEditor ed(gradient(800, 400));
        QCOMPARE(ed.render(200).size(), QSize(200, 100));
        QCOMPARE(ed.render(5000).size(), QSize(800, 400)); // never enlarges
        EditState s;
        s.crop = QRect(0, 0, 400, 400);
        s.rotation = 90;
        s.pixelate = {QRect(0, 0, 200, 200)};
        s.strokes = {{QColor(Qt::red), 20, {QPointF(10, 10), QPointF(300, 300)}}};
        ed.commit(s);
        QCOMPARE(ed.render(100).size(), QSize(100, 100));
        QCOMPARE(ed.render().size(), QSize(400, 400));
    }
    void loadUprightHandlesOddFormats()
    {
        QString err;
        // Orientation 6 -> portrait
        const QString jpg = work.filePath("o6.jpg");
        QVERIFY(gradient(120, 80).convertToFormat(QImage::Format_RGB32).save(jpg));
        {
            auto image = Exiv2::ImageFactory::open(jpg.toStdString());
            image->readMetadata();
            image->exifData()["Exif.Image.Orientation"] = uint16_t(6);
            image->writeMetadata();
        }
        auto up = ImageEditor::loadUpright(jpg, &err);
        QVERIFY2(up, qPrintable(err));
        QCOMPARE(up->size(), QSize(80, 120));
        // 16 bit RGB
        const QString p16 = work.filePath("rgb16.png");
        QImage rgb64(30, 20, QImage::Format_RGBX64);
        rgb64.fill(QColor(10, 200, 30));
        QVERIFY(rgb64.save(p16));
        up = ImageEditor::loadUpright(p16, &err);
        QVERIFY2(up, qPrintable(err));
        QCOMPARE(up->format(), QImage::Format_RGB32);
        QVERIFY(!up->hasAlphaChannel());
        QCOMPARE(up->size(), QSize(30, 20));
        // grey
        const QString pg = work.filePath("grey.png");
        QImage grey(30, 20, QImage::Format_Grayscale8);
        grey.fill(77);
        QVERIFY(grey.save(pg));
        up = ImageEditor::loadUpright(pg, &err);
        QVERIFY2(up, qPrintable(err));
        QVERIFY(!up->hasAlphaChannel());
        QCOMPARE(qRed(up->pixel(3, 3)), 77);
        // alpha stays
        const QString pa = work.filePath("alpha.png");
        QImage alpha(30, 20, QImage::Format_ARGB32);
        alpha.fill(QColor(255, 0, 0, 100));
        QVERIFY(alpha.save(pa));
        up = ImageEditor::loadUpright(pa, &err);
        QVERIFY2(up, qPrintable(err));
        QVERIFY(up->hasAlphaChannel());
        QCOMPARE(qAlpha(up->pixel(3, 3)), 100);
        // indexed
        const QString pi = work.filePath("indexed.png");
        QVERIFY(gradient(30, 20).convertToFormat(QImage::Format_RGB32).convertToFormat(QImage::Format_Indexed8).save(pi));
        up = ImageEditor::loadUpright(pi, &err);
        QVERIFY2(up, qPrintable(err));
        QVERIFY(!up->hasAlphaChannel());
        // CMYK JPEG (only if ImageMagick is around)
        const QString cmyk = work.filePath("cmyk.jpg");
        if (QProcess::execute("convert", {"-size", "40x30", "gradient:red-blue", "-colorspace", "CMYK", cmyk}) == 0) {
            up = ImageEditor::loadUpright(cmyk, &err);
            QVERIFY2(up, qPrintable(err));
            QCOMPARE(up->size(), QSize(40, 30));
            QVERIFY(!up->hasAlphaChannel());
        }
        // 400 megapixel header only: refused before decoding
        const QString huge = work.filePath("huge.png");
        {
            QByteArray ihdr = be32(20000) + be32(20000) + QByteArray::fromHex("0800000000"); // 8 bit grey
            QByteArray png = QByteArray::fromHex("89504e470d0a1a0a");
            const auto chunk = [&](const char *type, const QByteArray &body) {
                const QByteArray tb = QByteArray(type) + body;
                png += be32(quint32(body.size())) + tb + be32(crc32(tb));
            };
            chunk("IHDR", ihdr);
            chunk("IEND", {});
            QFile f(huge);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(png);
        }
        up = ImageEditor::loadUpright(huge, &err);
        QVERIFY(!up);
        QVERIFY(!err.isEmpty());
        // garbage and missing files
        const QString junk = work.filePath("junk.jpg");
        QFile f(junk);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("not an image");
        f.close();
        err.clear();
        QVERIFY(!ImageEditor::loadUpright(junk, &err));
        QVERIFY(!err.isEmpty());
        err.clear();
        QVERIFY(!ImageEditor::loadUpright(work.filePath("missing.png"), &err));
        QVERIFY(!err.isEmpty());
    }
};

QTEST_GUILESS_MAIN(tst_Editor)
#include "tst_editor.moc"
