#include "OpenCvSteps.h"

#include <QFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>

#ifdef GALGAL_HAS_OPENCV
#include <opencv2/dnn.hpp>
#include <opencv2/objdetect/face.hpp>
#endif

namespace Preprocess {

namespace {
// planar channels in the order given (0 = R, 1 = G, 2 = B), pixel value mapped by `map`
template<typename F>
QVector<float> planar(const QImage &src, const int order[3], F map)
{
    const QImage img = src.convertToFormat(QImage::Format_RGB32);
    const int w = img.width(), h = img.height();
    QVector<float> out(3 * w * h);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const int rgb[3] = {qRed(line[x]), qGreen(line[x]), qBlue(line[x])};
            for (int c = 0; c < 3; ++c) {
                out[c * w * h + y * w + x] = map(rgb[order[c]]);
            }
        }
    }
    return out;
}
}

QVector<float> yunetInput(const QImage &img, QSize *size)
{
    if (img.isNull()) {
        if (size) {
            *size = QSize();
        }
        return {};
    }
    const double scale = std::min(1.0, 640.0 / std::max(img.width(), img.height()));
    auto round32 = [](double v) { return std::max(32, int(std::lround(v / 32.0)) * 32); };
    const QSize target(round32(img.width() * scale), round32(img.height() * scale));
    if (size) {
        *size = target;
    }
    static const int bgr[3] = {2, 1, 0};
    return planar(img.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), bgr, [](int v) { return float(v); });
}

QVector<float> sfaceInput(const QImage &faceCrop)
{
    if (faceCrop.isNull()) {
        return {};
    }
    static const int bgr[3] = {2, 1, 0};
    return planar(faceCrop.scaled(112, 112, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), bgr, [](int v) { return float(v); });
}

QVector<double> probabilities(const QVector<float> &scores)
{
    QVector<double> out(scores.size());
    if (scores.isEmpty()) {
        return out;
    }
    double sum = 0;
    bool nonNegative = true;
    float maxv = scores[0];
    for (const float f : scores) {
        sum += f;
        nonNegative = nonNegative && f >= 0;
        maxv = std::max(maxv, f);
    }
    if (nonNegative && std::fabs(sum - 1.0) < 1e-3) {
        for (qsizetype i = 0; i < scores.size(); ++i) {
            out[i] = scores[i];
        }
        return out;
    }
    double total = 0;
    for (qsizetype i = 0; i < scores.size(); ++i) {
        out[i] = std::exp(double(scores[i] - maxv));
        total += out[i];
    }
    for (double &v : out) {
        v /= total;
    }
    return out;
}

QVector<float> efficientNetInput(const QImage &img, int edge)
{
    if (img.isNull() || edge <= 0) {
        return {};
    }
    static const int rgb[3] = {0, 1, 2};
    return planar(img.scaled(edge, edge, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), rgb, [](int v) { return (float(v) - 127.f) / 128.f; });
}

}

#ifdef GALGAL_HAS_OPENCV
namespace {

cv::Mat bgrMat(const QImage &src)
{
    const QImage img = src.convertToFormat(QImage::Format_BGR888);
    return cv::Mat(img.height(), img.width(), CV_8UC3, const_cast<uchar *>(img.constBits()), size_t(img.bytesPerLine())).clone();
}

class YuNetDetector : public FaceDetector
{
public:
    explicit YuNetDetector(const QString &model)
        : m_model(model.toStdString())
    {
        m_net = cv::FaceDetectorYN::create(m_model, "", cv::Size(320, 320), 0.6f, 0.3f, 5000);
    }
    bool ok() const { return !m_net.empty(); }
    QList<DetectedFace> detect(const QImage &upright) override
    {
        QList<DetectedFace> out;
        if (upright.isNull()) {
            return out;
        }
        try {
            QSize size;
            Preprocess::yunetInput(upright, &size); // only to decide the working size
            const QImage scaled = upright.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            m_net->setInputSize(cv::Size(size.width(), size.height()));
            cv::Mat faces;
            m_net->detect(bgrMat(scaled), faces);
            for (int i = 0; i < faces.rows; ++i) {
                const float *r = faces.ptr<float>(i);
                QRectF box(r[0] / size.width(), r[1] / size.height(), r[2] / size.width(), r[3] / size.height());
                box = box.intersected(QRectF(0, 0, 1, 1));
                if (box.width() > 0 && box.height() > 0) {
                    DetectedFace f;
                    f.box = box;
                    f.confidence = double(r[14]);
                    for (int k = 0; k < 5; ++k) { // landmarks: x, y pairs after the box
                        f.landmarks.append(QPointF(r[4 + 2 * k] / size.width(), r[5 + 2 * k] / size.height()));
                    }
                    out.append(f);
                }
            }
        } catch (const cv::Exception &) {
            out.clear();
        }
        return out;
    }

private:
    std::string m_model;
    cv::Ptr<cv::FaceDetectorYN> m_net;
};

class SFaceEmbedder : public FaceEmbedder
{
public:
    explicit SFaceEmbedder(const QString &model) { m_net = cv::FaceRecognizerSF::create(model.toStdString(), ""); }
    bool ok() const { return !m_net.empty(); }
    QString version() const override { return QStringLiteral("sface-2021dec"); }
    // SFace and its 0.363 threshold assume faces aligned by YuNet's landmarks
    std::optional<QVector<float>> embedFace(const QImage &upright, const DetectedFace &face) override
    {
        if (face.landmarks.size() != 5 || upright.isNull()) {
            return FaceEmbedder::embedFace(upright, face);
        }
        try {
            const double w = upright.width(), h = upright.height();
            cv::Mat row(1, 15, CV_32F);
            float *p = row.ptr<float>(0);
            p[0] = float(face.box.x() * w);
            p[1] = float(face.box.y() * h);
            p[2] = float(face.box.width() * w);
            p[3] = float(face.box.height() * h);
            for (int k = 0; k < 5; ++k) {
                p[4 + 2 * k] = float(face.landmarks[k].x() * w);
                p[5 + 2 * k] = float(face.landmarks[k].y() * h);
            }
            p[14] = float(face.confidence);
            cv::Mat aligned;
            m_net->alignCrop(bgrMat(upright), row, aligned);
            cv::Mat feature;
            m_net->feature(aligned, feature);
            QVector<float> v(int(feature.total()));
            std::copy(feature.ptr<float>(0), feature.ptr<float>(0) + v.size(), v.begin());
            if (!FaceMath::l2Normalize(v)) {
                return std::nullopt;
            }
            return v;
        } catch (const cv::Exception &) {
            return std::nullopt;
        }
    }
    std::optional<QVector<float>> embed(const QImage &faceCrop) override
    {
        if (faceCrop.isNull()) {
            return std::nullopt;
        }
        try {
            cv::Mat feature;
            m_net->feature(bgrMat(faceCrop.scaled(112, 112, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)), feature);
            QVector<float> v(int(feature.total()));
            std::copy(feature.ptr<float>(0), feature.ptr<float>(0) + v.size(), v.begin());
            if (!FaceMath::l2Normalize(v)) {
                return std::nullopt;
            }
            return v;
        } catch (const cv::Exception &) {
            return std::nullopt;
        }
    }

private:
    cv::Ptr<cv::FaceRecognizerSF> m_net;
};

class EfficientNetClassifier : public ImageClassifier
{
public:
    EfficientNetClassifier(const QString &model, const QStringList &labels, int edge)
        : m_labels(labels)
        , m_edge(edge)
    {
        try {
            m_net = cv::dnn::readNetFromONNX(model.toStdString());
        } catch (const cv::Exception &) {
        }
    }
    bool ok() const { return !m_net.empty() && m_labels.size() == 1000; }
    QList<QPair<QString, double>> classify(const QImage &image, int maxResults) override
    {
        QList<QPair<QString, double>> out;
        const QVector<float> in = Preprocess::efficientNetInput(image, m_edge);
        if (in.isEmpty()) {
            return out;
        }
        try {
            const int dims[4] = {1, 3, m_edge, m_edge};
            cv::Mat blob(4, dims, CV_32F, const_cast<float *>(in.constData()));
            m_net.setInput(blob);
            const cv::Mat scores = m_net.forward();
            const int n = int(scores.total());
            if (n != m_labels.size()) {
                return out;
            }
            // the model may or may not end in a softmax
            const float *p = scores.ptr<float>(0);
            const QVector<double> prob = Preprocess::probabilities(QVector<float>(p, p + n));
            QList<int> idx(n);
            std::iota(idx.begin(), idx.end(), 0);
            std::partial_sort(idx.begin(), idx.begin() + std::min(n, maxResults), idx.end(), [&](int a, int b) { return prob[a] > prob[b]; });
            for (int i = 0; i < std::min(n, maxResults); ++i) {
                out.append({m_labels[idx[i]], prob[idx[i]]});
            }
        } catch (const cv::Exception &) {
            out.clear();
        }
        return out;
    }

private:
    cv::dnn::Net m_net;
    QStringList m_labels;
    int m_edge;
};

}
#endif

std::unique_ptr<FaceDetector> createFaceDetector(const ModelLocator &models)
{
#ifdef GALGAL_HAS_OPENCV
    if (const auto p = models.path(ModelKind::YuNet)) {
        try {
            auto d = std::make_unique<YuNetDetector>(*p);
            if (d->ok()) {
                return d;
            }
        } catch (const cv::Exception &) {
        }
    }
#else
    Q_UNUSED(models)
#endif
    return nullptr;
}

std::unique_ptr<FaceEmbedder> createFaceEmbedder(const ModelLocator &models)
{
#ifdef GALGAL_HAS_OPENCV
    if (const auto p = models.path(ModelKind::SFace)) {
        try {
            auto e = std::make_unique<SFaceEmbedder>(*p);
            if (e->ok()) {
                return e;
            }
        } catch (const cv::Exception &) {
        }
    }
#else
    Q_UNUSED(models)
#endif
    return nullptr;
}

std::unique_ptr<ImageClassifier> createImageClassifier(const ModelLocator &models, bool large)
{
#ifdef GALGAL_HAS_OPENCV
    const auto model = models.path(large ? ModelKind::EfficientNetLite2 : ModelKind::EfficientNetLite0);
    const auto labelsPath = models.path(ModelKind::ImageNetLabels);
    if (model && labelsPath) {
        QFile f(*labelsPath);
        QStringList labels;
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&f);
            while (!in.atEnd()) {
                labels << in.readLine().trimmed();
            }
        }
        while (!labels.isEmpty() && labels.last().isEmpty()) {
            labels.removeLast();
        }
        auto c = std::make_unique<EfficientNetClassifier>(*model, labels, large ? 260 : 224);
        if (c->ok()) {
            return c;
        }
    }
#else
    Q_UNUSED(models)
    Q_UNUSED(large)
#endif
    return nullptr;
}
