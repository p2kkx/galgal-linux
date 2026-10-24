#include "ImageTransform.h"

#include <QTransform>

QImage applyOrientation(const QImage &image, int orientation)
{
    if (image.isNull() || orientation < 2 || orientation > 8) {
        return image;
    }
    const auto turned = [](const QImage &img, qreal degrees) { return img.transformed(QTransform().rotate(degrees), Qt::SmoothTransformation); };
    switch (orientation) {
    case 2:
        return image.mirrored(true, false);
    case 3:
        return turned(image, 180);
    case 4:
        return image.mirrored(false, true);
    case 5:
        return turned(image.mirrored(true, false), 270);
    case 6:
        return turned(image, 90);
    case 7:
        return turned(image.mirrored(true, false), 90);
    case 8:
        return turned(image, 270);
    }
    return image;
}
