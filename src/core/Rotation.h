#pragma once

#include <QString>

enum class RotateResult { Ok, ReadOnly, Unsupported, Failed };

// Orientation (EXIF values 1-8) after a 90 degree turn; invalid values count as 1.
int rotatedOrientation(int orientation, bool clockwise);

// Lossless rotation by changing the orientation tag (EXIF for JPEG/TIFF, XMP tiff:Orientation for PNG/WebP).
// The file's access/modification times are kept. HEIC/AVIF/GIF/videos are refused as Unsupported.
RotateResult rotate(const QString &path, bool clockwise, int *newOrientation);
