#!/bin/sh
# Usage: make-testdata.sh <outdir>
# Creates photo.jpg (600x400, EXIF DateTimeDigitized 2023-10-05 12:34:56, GPS 52.5N 13.25E, Orientation 6),
# pic.png (100x80) and clip.mp4 (2 s, 320x240).
set -e
out="$1"
[ -n "$out" ] || { echo "usage: $0 <outdir>" >&2; exit 2; }
mkdir -p "$out"
convert -size 600x400 gradient:red-blue "$out/photo.jpg"
exiv2 -M"set Exif.Photo.DateTimeDigitized Ascii 2023:10:05 12:34:56" \
      -M"set Exif.Image.Orientation Short 6" \
      -M"set Exif.GPSInfo.GPSLatitudeRef Ascii N" \
      -M"set Exif.GPSInfo.GPSLatitude Rational 52/1 30/1 0/1" \
      -M"set Exif.GPSInfo.GPSLongitudeRef Ascii E" \
      -M"set Exif.GPSInfo.GPSLongitude Rational 13/1 15/1 0/1" \
      mo "$out/photo.jpg"
convert -size 100x80 xc:green "$out/pic.png"
ffmpeg -v quiet -y -f lavfi -i testsrc=duration=2:size=320x240:rate=10 -pix_fmt yuv420p "$out/clip.mp4"
