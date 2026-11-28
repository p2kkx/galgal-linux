# galgal-linux

KDE-Desktop-Version der Android-Galerie galgal (C++20, Qt 6.8, Kirigami, KF6 6.13).

## Bauen und Starten

```
sudo bash scripts/setup-toolchain.sh   # einmalig, Debian 13
cmake -B build -G Ninja && cmake --build build
./build/bin/galgal-linux
ctest --test-dir build --output-on-failure
```

Design: `docs/superpowers/specs/`, Pläne: `docs/superpowers/plans/`.

## Lizenz und Quellen

Lizenz: [GNU General Public License v3.0](LICENSE).

- **Bibliotheken:** Qt 6 (LGPL-3.0), KDE Frameworks 6 mit Kirigami, KIO, KConfig, KI18n und Kirigami Addons (LGPL-2.1 oder neuer), QtKeychain (BSD-2-Clause), Exiv2 (GPL-2.0 oder neuer); optional OpenCV (Apache-2.0) und Tesseract (Apache-2.0).
- **Vorlage:** Desktop-Ableger der Android-App [galgal](https://github.com/p2kkx/galgal) (GPL-3.0), mit derselben Bildsprache und denselben Dateiformaten (XMP).
- Nextcloud ist eine Marke der Nextcloud GmbH; dieses Projekt ist nicht mit ihr verbunden.
