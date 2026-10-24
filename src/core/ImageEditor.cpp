#include "ImageEditor.h"

#include <QImageReader>
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <cmath>

#include "ImageTransform.h"
#include "MetadataReader.h"

namespace {

constexpr int kAllocationLimitMb = 1024;

// Colour matrices work like the phone app's (feature-editor/ColorAdjustments.kt): preset first, then saturation,
// contrast, brightness, offsets on the 0…255 scale.
struct Mat {
    float m[3][4];
};

Mat identity()
{
    return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
}

// `second` applied after `first`
Mat then(const Mat &first, const Mat &second)
{
    Mat r{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            float v = j == 3 ? second.m[i][3] : 0;
            for (int k = 0; k < 3; ++k) {
                v += second.m[i][k] * first.m[k][j];
            }
            r.m[i][j] = v;
        }
    }
    return r;
}

Mat saturationMatrix(float s)
{
    constexpr float lr = 0.213f, lg = 0.715f, lb = 0.072f;
    const float i = 1 - s;
    return {{{lr * i + s, lg * i, lb * i, 0}, {lr * i, lg * i + s, lb * i, 0}, {lr * i, lg * i, lb * i + s, 0}}};
}

Mat presetMatrix(EditPreset preset)
{
    switch (preset) {
    case EditPreset::Original:
        return identity();
    case EditPreset::Warm:
        return {{{1, 0, 0, 18}, {0, 1, 0, 6}, {0, 0, 1, -18}}};
    case EditPreset::Cool:
        return {{{1, 0, 0, -18}, {0, 1, 0, 0}, {0, 0, 1, 18}}};
    case EditPreset::Vivid:
        return saturationMatrix(1.5f);
    case EditPreset::BlackWhite:
        return saturationMatrix(0);
    case EditPreset::Sepia:
        return {{{0.393f, 0.769f, 0.189f, 0}, {0.349f, 0.686f, 0.168f, 0}, {0.272f, 0.534f, 0.131f, 0}}};
    }
    return identity();
}

bool isIdentity(const Mat &m)
{
    const Mat id = identity();
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            if (std::fabs(m.m[i][j] - id.m[i][j]) > 1e-6f) {
                return false;
            }
        }
    }
    return true;
}

Mat gradingMatrix(const EditState &s)
{
    Mat m = then(identity(), presetMatrix(s.preset));
    if (s.saturation != 0) {
        m = then(m, saturationMatrix(std::max(0.0f, 1.0f + float(s.saturation))));
    }
    if (s.contrast != 0) {
        const float c = 1.0f + float(s.contrast);
        const float t = (1 - c) * 128;
        m = then(m, {{{c, 0, 0, t}, {0, c, 0, t}, {0, 0, c, t}}});
    }
    if (s.brightness != 0) {
        const float b = float(s.brightness) * 128;
        m = then(m, {{{1, 0, 0, b}, {0, 1, 0, b}, {0, 0, 1, b}}});
    }
    return m;
}

inline int clamp255(float v)
{
    return v <= 0 ? 0 : v >= 255 ? 255 : int(v + 0.5f);
}

void applyMatrix(QImage &img, const Mat &m)
{
    if (isIdentity(m)) {
        return;
    }
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const float r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            line[x] = qRgba(clamp255(m.m[0][0] * r + m.m[0][1] * g + m.m[0][2] * b + m.m[0][3]),
                            clamp255(m.m[1][0] * r + m.m[1][1] * g + m.m[1][2] * b + m.m[1][3]),
                            clamp255(m.m[2][0] * r + m.m[2][1] * g + m.m[2][2] * b + m.m[2][3]),
                            qAlpha(line[x]));
        }
    }
}

// Blocks of `block` pixels counted from the rectangle's corner, each filled with its average colour.
void pixelate(QImage &img, const QRect &rect, int block)
{
    const QRect area = rect & img.rect();
    if (area.isEmpty() || block < 1) {
        return;
    }
    const int firstX = rect.left() + ((area.left() - rect.left()) / block) * block;
    const int firstY = rect.top() + ((area.top() - rect.top()) / block) * block;
    for (int by = firstY; by <= area.bottom(); by += block) {
        for (int bx = firstX; bx <= area.right(); bx += block) {
            const QRect cell = QRect(bx, by, block, block) & area;
            qint64 a = 0, r = 0, g = 0, b = 0;
            for (int y = cell.top(); y <= cell.bottom(); ++y) {
                const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = cell.left(); x <= cell.right(); ++x) {
                    a += qAlpha(line[x]);
                    r += qRed(line[x]);
                    g += qGreen(line[x]);
                    b += qBlue(line[x]);
                }
            }
            const qint64 n = qint64(cell.width()) * cell.height();
            const QRgb avg = qRgba(int(r / n), int(g / n), int(b / n), int(a / n));
            for (int y = cell.top(); y <= cell.bottom(); ++y) {
                auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                std::fill(line + cell.left(), line + cell.right() + 1, avg);
            }
        }
    }
}

void drawStrokes(QImage &img, const QList<Stroke> &strokes, double scale, const QPoint &origin)
{
    if (strokes.isEmpty()) {
        return;
    }
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(scale, scale);
    p.translate(-origin);
    for (const Stroke &s : strokes) {
        if (s.points.isEmpty()) {
            continue;
        }
        QPen pen(s.color, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        if (s.points.size() == 1) {
            p.drawPoint(s.points.first());
        } else {
            p.drawPolyline(s.points.constData(), int(s.points.size()));
        }
    }
}

QImage toWorkingFormat(const QImage &img)
{
    return img.format() == QImage::Format_ARGB32 ? img : img.convertToFormat(QImage::Format_ARGB32);
}

}

ImageEditor::ImageEditor(const QImage &upright)
    : m_source(upright)
{
    m_undo.append(EditState{});
}

std::optional<QImage> ImageEditor::loadUpright(const QString &path, QString *error)
{
    const auto fail = [error](const QString &message) -> std::optional<QImage> {
        if (error) {
            *error = message;
        }
        return std::nullopt;
    };
    QImageReader::setAllocationLimit(kAllocationLimitMb);
    QImageReader reader(path);
    reader.setAutoTransform(false); // orientation also comes from XMP (PNG/WebP), applied below
    if (!reader.canRead()) {
        return fail(reader.errorString().isEmpty() ? QStringLiteral("Unsupported or damaged image") : reader.errorString());
    }
    const QSize size = reader.size();
    if (size.isValid() && qint64(size.width()) * size.height() * 4 > qint64(kAllocationLimitMb) * 1024 * 1024) {
        return fail(QStringLiteral("Image too large to edit (%1 megapixels)").arg(qint64(size.width()) * size.height() / 1'000'000));
    }
    QImage img = reader.read();
    if (img.isNull()) {
        return fail(reader.errorString().isEmpty() ? QStringLiteral("Image could not be decoded") : reader.errorString());
    }
    img = applyOrientation(img, MetadataReader::read(path).orientation);
    img = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (img.isNull()) {
        return fail(QStringLiteral("Image format is not supported"));
    }
    return img;
}

EditState ImageEditor::normalised(const EditState &requested) const
{
    EditState s = requested;
    if (!s.crop.isNull()) {
        s.crop &= m_source.rect();
        if (s.crop.isEmpty() || s.crop == m_source.rect()) {
            s.crop = QRect();
        }
    }
    s.rotation = (((s.rotation / 90) % 4) + 4) % 4 * 90;
    s.brightness = std::clamp(s.brightness, -1.0, 1.0);
    s.contrast = std::clamp(s.contrast, -1.0, 1.0);
    s.saturation = std::clamp(s.saturation, -1.0, 1.0);
    return s;
}

void ImageEditor::commit(const EditState &requested)
{
    const EditState s = normalised(requested);
    if (s == m_undo.last()) {
        return;
    }
    m_undo.append(s);
    m_redo.clear();
}

void ImageEditor::amend(const EditState &requested)
{
    if (!canUndo()) {
        commit(requested);
        return;
    }
    m_undo.last() = normalised(requested);
    m_redo.clear();
}

void ImageEditor::undo()
{
    if (canUndo()) {
        m_redo.append(m_undo.takeLast());
    }
}

void ImageEditor::redo()
{
    if (canRedo()) {
        m_undo.append(m_redo.takeLast());
    }
}

QImage ImageEditor::renderState(const EditState &requested, int maxEdge) const
{
    const EditState s = normalised(requested);
    const QRect crop = s.crop.isNull() ? m_source.rect() : s.crop;
    // pixel operations commute with cropping, so the crop comes first and everything else works on the smaller image
    QImage work = toWorkingFormat(m_source.copy(crop));
    double scale = 1;
    if (maxEdge > 0 && std::max(work.width(), work.height()) > maxEdge) {
        scale = double(maxEdge) / std::max(work.width(), work.height());
        work = work.scaled(std::max(1, int(std::lround(work.width() * scale))), std::max(1, int(std::lround(work.height() * scale))),
                           Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    const int block = std::max(8, std::max(m_source.width(), m_source.height()) / 125); // source pixels
    const int scaledBlock = std::max(1, int(std::lround(block * scale)));
    for (const QRect &r : s.pixelate) {
        const QRectF moved = QRectF(r).translated(-crop.topLeft());
        pixelate(work, QRect(QPoint(int(std::lround(moved.left() * scale)), int(std::lround(moved.top() * scale))),
                             QPoint(int(std::lround(moved.right() * scale)) - 1, int(std::lround(moved.bottom() * scale)) - 1)),
                 scaledBlock);
    }
    applyMatrix(work, gradingMatrix(s));
    drawStrokes(work, s.strokes, scale, crop.topLeft());
    if (s.rotation != 0) {
        work = work.transformed(QTransform().rotate(s.rotation));
    }
    return work;
}
