#!/bin/sh
# Installs the build dependencies of galgal-linux on Debian 13 (trixie). Run with sudo.
set -e
apt-get install -y --no-install-recommends \
  cmake ninja-build extra-cmake-modules pkg-config gettext \
  qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-svg-dev qt6-tools-dev \
  qt6-multimedia-dev qt6-location-dev qt6-positioning-dev qml6-module-qtlocation qt6-location-plugins \
  libkirigami-dev kirigami-addons-dev \
  libkf6i18n-dev libkf6config-dev libkf6coreaddons-dev libkf6kio-dev libkf6purpose-dev \
  libkf6dbusaddons-dev libkf6iconthemes-dev qtkeychain-qt6-dev \
  libexiv2-dev exiv2 libopencv-dev libtesseract-dev tesseract-ocr-deu ffmpeg
