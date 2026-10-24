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
