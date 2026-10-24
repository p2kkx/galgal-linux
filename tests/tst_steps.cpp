#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>

#include "AnalysisSteps.h"
#include "ModelLocator.h"
#include "OpenCvSteps.h"
#include "TesseractOcr.h"

class tst_Steps : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void locatorFindsAndReportsMissingModels()
    {
        QTemporaryDir dir;
        ModelLocator loc(dir.path());
        QCOMPARE(loc.dir(), dir.path());
        QVERIFY(!loc.path(ModelKind::YuNet).has_value());
        QCOMPARE(loc.missing().size(), 5); // 4 models + labels
        QFile f(dir.filePath("face_detection_yunet_2023mar.onnx"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QVERIFY(loc.path(ModelKind::YuNet).has_value());
        QCOMPARE(loc.missing().size(), 4);
        QFile empty(dir.filePath("face_recognition_sface_2021dec.onnx"));
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        QVERIFY(loc.path(ModelKind::SFace).has_value());
    }
    void factoriesReturnNullWithoutModels()
    {
        QTemporaryDir dir;
        ModelLocator loc(dir.path());
        QVERIFY(!createFaceDetector(loc));
        QVERIFY(!createFaceEmbedder(loc));
        QVERIFY(!createImageClassifier(loc, false));
        // an unreadable (empty) model file is not "available" either
        QFile f(dir.filePath("face_detection_yunet_2023mar.onnx"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QVERIFY(!createFaceDetector(loc));
        QVERIFY(!createOcrEngine("no_such_language_xyz"));
    }
    void preprocessingShapes()
    {
        QImage img(100, 50, QImage::Format_RGB32);
        img.fill(qRgb(10, 20, 30));
        // YuNet: BGR, 0..255, sides rounded to multiples of 32 after scaling the long side to at most 640
        QSize size;
        const QVector<float> yu = Preprocess::yunetInput(img, &size);
        QCOMPARE(size.width() % 32, 0);
        QCOMPARE(size.height() % 32, 0);
        QCOMPARE(yu.size(), 3 * size.width() * size.height());
        QCOMPARE(yu[0], 30.f);                                  // plane 0 = blue
        QCOMPARE(yu[size.width() * size.height()], 20.f);       // plane 1 = green
        QCOMPARE(yu[2 * size.width() * size.height()], 10.f);   // plane 2 = red
        // SFace: 112x112 BGR
        const QVector<float> sf = Preprocess::sfaceInput(img);
        QCOMPARE(sf.size(), 3 * 112 * 112);
        QCOMPARE(sf[0], 30.f);
        // EfficientNet-Lite: RGB, (x - 127) / 128
        const QVector<float> ef = Preprocess::efficientNetInput(img, 224);
        QCOMPARE(ef.size(), 3 * 224 * 224);
        QVERIFY(qAbs(ef[0] - (10 - 127) / 128.f) < 1e-6);
        QVERIFY(qAbs(ef[224 * 224] - (20 - 127) / 128.f) < 1e-6);
        QVERIFY(Preprocess::yunetInput(QImage(), &size).isEmpty());
    }
    void scoresBecomeProbabilitiesWhetherOrNotTheModelEndsInSoftmax()
    {
        // already probabilities (non-negative, sum 1): left alone, a second softmax would flatten them to ~1/N
        const QVector<double> probs = Preprocess::probabilities({0.9f, 0.05f, 0.05f});
        QVERIFY(qAbs(probs[0] - 0.9) < 1e-6);
        // logits: softmax
        const QVector<double> soft = Preprocess::probabilities({2.f, 1.f, 0.f});
        QVERIFY(qAbs(soft[0] + soft[1] + soft[2] - 1.0) < 1e-9);
        QVERIFY(soft[0] > soft[1] && soft[1] > soft[2]);
        QVERIFY(qAbs(soft[0] - 0.6652) < 1e-3);
        // negative values can only be logits
        const QVector<double> neg = Preprocess::probabilities({-1.f, 0.5f});
        QVERIFY(neg[1] > neg[0] && qAbs(neg[0] + neg[1] - 1.0) < 1e-9);
        QVERIFY(Preprocess::probabilities({}).isEmpty());
        // 1000 near-uniform non-negative scores that do not sum to 1 are logits, not probabilities
        QVector<float> flat(1000, 0.5f);
        QVERIFY(qAbs(Preprocess::probabilities(flat)[0] - 0.001) < 1e-9);
    }
    void landmarksAlignTheCropForEmbedding()
    {
        // the default embedding path crops with a margin, so an embedder without alignment still gets a usable image
        struct Spy : FaceEmbedder {
            QSize seen;
            QString version() const override { return "spy"; }
            std::optional<QVector<float>> embed(const QImage &c) override { seen = c.size(); return QVector<float>{1.f}; }
        } spy;
        QImage img(200, 100, QImage::Format_RGB32);
        img.fill(Qt::gray);
        DetectedFace f;
        f.box = QRectF(0.25, 0.25, 0.5, 0.5);
        QVERIFY(spy.embedFace(img, f).has_value());
        QCOMPARE(spy.seen, QSize(140, 70)); // 100×50 box + 20 % margin on each side
        f.box = QRectF(0.0, 0.0, 0.01, 0.01); // too small to be a face
        QVERIFY(!spy.embedFace(img, f).has_value());
    }
    void l2NormalisationAndCosine()
    {
        QVector<float> v{3, 4};
        QVERIFY(FaceMath::l2Normalize(v));
        QVERIFY(qAbs(v[0] - 0.6f) < 1e-6 && qAbs(v[1] - 0.8f) < 1e-6);
        QVector<float> zero{0, 0, 0};
        QVERIFY(!FaceMath::l2Normalize(zero)); // zero vectors cannot be normalised
        QVector<float> none;
        QVERIFY(!FaceMath::l2Normalize(none));
        QVERIFY(qAbs(FaceMath::cosine({1, 0}, {1, 0}) - 1.0) < 1e-9);
        QVERIFY(qAbs(FaceMath::cosine({1, 0}, {0, 1})) < 1e-9);
        QVERIFY(qAbs(FaceMath::cosine({1, 0}, {-1, 0}) + 1.0) < 1e-9);
        QCOMPARE(FaceMath::cosine({1, 0}, {1, 0, 0}), -2.0); // different lengths never match
        const QByteArray bytes = FaceMath::toBytes({0.5f, -1.f});
        QCOMPARE(bytes.size(), 8);
        QCOMPARE(FaceMath::fromBytes(bytes), (QVector<float>{0.5f, -1.f}));
    }
    void realModelsRunIfPresent()
    {
        ModelLocator loc;
        auto detector = createFaceDetector(loc);
        auto embedder = createFaceEmbedder(loc);
        auto classifier = createImageClassifier(loc, false);
        if (!detector || !embedder || !classifier) {
            QSKIP("models not installed (scripts/fetch-models.sh)");
        }
        QImage flat(320, 240, QImage::Format_RGB32);
        flat.fill(Qt::darkGreen);
        QVERIFY(detector->detect(flat).isEmpty());
        const auto emb = embedder->embed(flat.scaled(112, 112));
        QVERIFY(emb.has_value());
        QCOMPARE(emb->size(), 128);
        double len = 0;
        for (const float f : *emb) {
            len += f * f;
        }
        QVERIFY(qAbs(std::sqrt(len) - 1.0) < 1e-4);
        const auto labels = classifier->classify(flat, 5);
        QVERIFY(labels.size() <= 5);
        for (const auto &l : labels) {
            QVERIFY(l.second >= 0 && l.second <= 1);
        }
    }
    void ocrOnRenderedText()
    {
        auto ocr = createOcrEngine("deu");
        if (!ocr) {
            QSKIP("tesseract or tessdata missing");
        }
        QImage img(600, 160, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        QFont font("sans-serif");
        font.setPixelSize(64);
        p.setFont(font);
        p.drawText(img.rect(), Qt::AlignCenter, "Hallo Welt 123");
        p.end();
        const QString text = ocr->recognize(img);
        QVERIFY2(text.contains("Hallo") && text.contains("123"), qPrintable(text));
        QVERIFY(ocr->recognize(QImage()).isEmpty());
    }
};

QTEST_MAIN(tst_Steps)
#include "tst_steps.moc"
