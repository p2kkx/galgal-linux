#pragma once

#include <QImage>

// Applies an EXIF orientation value (1-8) so the image appears upright.
QImage applyOrientation(const QImage &image, int orientation);
