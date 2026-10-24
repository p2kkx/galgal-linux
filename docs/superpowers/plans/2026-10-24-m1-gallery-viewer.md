# galgal-linux Meilenstein 1 (Pakete 0–3: Toolchain, Gerüst, Index & Galerie, Viewer) – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Eine startbare KDE-App, die die lokalen Bibliotheksordner indexiert, als Raster mit Datumsabschnitten, Sortierung, Spaltenzoom und Zeitsprung-Leiste zeigt und einen Viewer mit Zoom, Drehen, Favorit, Löschen (freedesktop-Papierkorb), Details und Papierkorb-Ansicht bietet.

**Architecture:** C++-Kern (`src/core/`, ohne QML-Abhängigkeit, voll unit-getestet) für DB, Scanner, Datumslogik, Metadaten, Thumbnails, Papierkorb; dünne QML-Schicht (`src/qml/`) über `QAbstractListModel`s und `Q_INVOKABLE`-Controller (`src/app/`). SQLite (WAL) ist die einzige Quelle für die UI; Scanner und Thumbnail-Erzeugung laufen in `QThreadPool`.

**Tech Stack:** C++20, Qt 6.8 (Core/Gui/Quick/Sql/Concurrent/Test), KF6 6.13 (Kirigami, KirigamiAddons FormCard, I18n, Config, CoreAddons, KIO), exiv2 0.28, ffmpeg-CLI (Video-Frames), CMake 3.31 + ECM + Ninja.

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` (Inventar: `docs/handy-feature-inventory.md`)

## Global Constraints

- Ziel nur Debian 13 / Plasma 6.3 / Qt 6.8 / KF6 6.13; keine Abhängigkeit außerhalb der Debian-Pakete aus Task 0.
- Metadaten-Schreiben (hier: Drehen) darf die Datei-mtime **nicht** ändern (`utimensat` mit gesicherter Zeit).
- Sichtbare Texte nur über `i18n()`/`i18nc()` (Basissprache Englisch, Deutsch als `po/de/galgal-linux.po` ab Task 1).
- Schreibweise überall klein: „galgal".
- App-ID `org.galgal.linux`, Binärname `galgal-linux`, KConfig-Datei `galgal-linuxrc`, DB `~/.local/share/galgal-linux/galgal.db`, Thumbnails `~/.cache/galgal-linux/thumbs/`.
- Unterstützte Endungen (case-insensitiv): Fotos `jpg jpeg png gif webp heic heif avif tif tiff`, Videos `mp4 mov m4v mkv webm 3gp`.
- Ordner und Dateien mit führendem Punkt werden ignoriert, wenn „Versteckte Ordner ausblenden" an ist (Default an).
- Smart-Datum = EXIF `DateTimeDigitized` (mit `OffsetTimeDigitized` falls vorhanden, sonst lokale Zone) → Datum im Dateinamen → Datei-mtime. Dateinamen-Regex exakt wie Handy:
  `(?<!\d)((?:19|20)\d{2})([-_.]?)(\d{2})\2(\d{2})(?:[-_ T.]?(\d{2})[-_.:]?(\d{2})(?:[-_.:]?(\d{2}))?)?` – Treffer mit Datum > morgen werden übersprungen.
- Abschnitte: „Heute", „Gestern", je Tag für die letzten 30 Tage, davor je Monat („Juli 2026"); bei Namenssortierung Großbuchstabe (Nicht-Buchstaben → „#").
- Commits nach jedem Task, Nachrichten auf Englisch, Abschluss-Zeilen laut Session-Attribution.

## Review Focus

1. **Dateien verschwinden/ändern sich während des Scans** (gelöscht, halb kopiert, keine Leserechte) → Scanner überspringt sie ohne Absturz, nächster Lauf korrigiert. Test in Task 3 (`tst_scanner::unreadableAndVanishingFiles`).
2. **Kaputte/exotische Bilder** (0 Byte, abgeschnittenes JPEG, HEIC ohne Plugin, Video ohne ffmpeg-Frame) → Platzhalter-Thumbnail, kein Hänger, keine Endlosschleife beim Neuversuch. Test in Task 4 (`tst_thumbnails::brokenFilesGivePlaceholder`).
3. **Bibliotheksordner überlappen oder sind Symlinks** (`~/Bilder` und `~/Bilder/Urlaub` beide eingetragen, Symlink-Schleife) → jede Datei genau einmal, kein Endlos-Rekurs. Test in Task 3 (`tst_scanner::overlappingRootsAndSymlinkLoop`).
4. **Drehen schreibgeschützter Dateien / Dateien ohne EXIF (PNG, HEIC)** → klare Fehlermeldung, Datei und mtime unverändert; PNG/WebP via XMP-`tiff:Orientation`, HEIC verweigert mit Hinweis. Test in Task 7 (`tst_rotation::readOnlyAndUnsupported`).
5. **Löschen, wenn der Papierkorb nicht verfügbar ist** (andere Partition ohne `.Trash-UID`, Netzlaufwerk) → Rückfrage „Endgültig löschen?" statt stillem Endgültig-Löschen. Test in Task 8 (`tst_trash::trashUnavailableAsksForPermanentDelete`).

---

## Dateistruktur

```
CMakeLists.txt                     Projekt, ECM, Abhängigkeiten, Unterverzeichnisse
scripts/setup-toolchain.sh         apt-Paketliste (Task 0)
org.galgal.linux.desktop           Starter + MimeType (Standard-Viewer folgt in M5)
org.galgal.linux.metainfo.xml      AppStream
icons/sc-apps-org.galgal.linux.png Icon (aus ../galgal/icon.png skaliert)
po/de/galgal-linux.po              Deutsch
src/main.cpp                       QApplication, KAboutData, KLocalizedContext, QML-Engine
src/core/                          (Bibliothek galgalcore, kein QML)
  MediaTypes.h                     enum MediaType, SortMode, Endungslisten
  MediaDates.{h,cpp}               Smart-Datum, EXIF-/Dateinamen-Parser
  Database.{h,cpp}                 Öffnen, WAL, Migrationen, Schema
  MediaRepository.{h,cpp}          CRUD/Abfragen auf media, trash_records
  MetadataReader.{h,cpp}           exiv2: EXIF-Datum, Maße, Orientierung, GPS, alle Tags
  LibraryScanner.{h,cpp}           Voll-/Delta-Scan der Bibliotheksordner
  LibraryWatcher.{h,cpp}           KDirWatch → Delta-Scan (entprellt)
  ThumbnailCache.{h,cpp}           Erzeugen/Lesen, EXIF-Rotation, ffmpeg-Frame
  Sections.{h,cpp}                 Abschnittsbildung für Raster
  Rotation.{h,cpp}                 verlustfreies Drehen + mtime-Erhalt
  TrashService.{h,cpp}             KIO-Trash, Wiederherstellen, Endgültig löschen
  FileTimes.{h,cpp}                mtime sichern/zurücksetzen (utimensat)
src/app/                           (QML-Brücke)
  Settings.kcfg / Settings.kcfgc   KConfigXT: libraryFolders, hideHiddenFolders, sortMode, columnCount, themeMode, logarithmicJumpMarks, detailsExpanded*
  MediaGridModel.{h,cpp}           QAbstractListModel: Zeilen = Abschnittsköpfe + Medien
  GalleryController.{h,cpp}        Scan auslösen, Sortierung, Auswahl, Löschen, Favorit
  ViewerController.{h,cpp}         aktueller Index, Drehen, Details-Daten
  ThumbnailImageProvider.{h,cpp}   QQuickAsyncImageProvider "image://thumb/<id>"
src/qml/
  Main.qml  GalleryPage.qml  MediaGrid.qml  MediaTile.qml  TimeJumpScrollbar.qml
  ViewerPage.qml  ZoomableImage.qml  DetailsPanel.qml  ExpandableSection.qml
  DeleteDialog.qml  TrashPage.qml  FavoritesPage.qml  SettingsPage.qml
tests/  tst_mediadates tst_database tst_scanner tst_thumbnails tst_sections
        tst_gridmodel tst_rotation tst_trash   (+ tests/data/ Beispielbilder, per Skript erzeugt)
```

---

### Task 0: Toolchain

**Files:** Create `scripts/setup-toolchain.sh`

- [x] **Step 1:** Skript mit `sudo apt install --no-install-recommends` und genau diesen Paketen: `cmake ninja-build extra-cmake-modules qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-svg-dev qt6-tools-dev qt6-multimedia-dev qt6-location-dev qt6-positioning-dev qml6-module-qtlocation libkirigami-dev kirigami-addons-dev libkf6i18n-dev libkf6config-dev libkf6coreaddons-dev libkf6kio-dev libkf6purpose-dev libkf6dbusaddons-dev libkf6iconthemes-dev qtkeychain-qt6-dev libexiv2-dev libopencv-dev libtesseract-dev tesseract-ocr-deu ffmpeg gettext`.
- [x] **Step 2:** Nutzer führt `! sudo bash scripts/setup-toolchain.sh` aus. Prüfen: `cmake --version` → 3.31.x, `pkg-config --modversion exiv2` → 0.28.5.
- [x] **Step 3:** Commit `Toolchain: apt package list for Debian 13`.

### Task 1: Gerüst – leeres Kirigami-Fenster mit Seitenleiste und Einstellungen

**Files:** Create `CMakeLists.txt`, `src/CMakeLists.txt`, `src/main.cpp`, `src/app/Settings.kcfg(c)`, `src/qml/Main.qml`, `src/qml/SettingsPage.qml`, `org.galgal.linux.desktop`, `org.galgal.linux.metainfo.xml`, `icons/…`, `po/de/galgal-linux.po`, `tests/CMakeLists.txt`, `README.md`, `PROGRESS.md`, `.gitignore` (`build/`)

**Interfaces:** Produces `Settings` (KConfigXT-Singleton, QML-registriert als `org.galgal.linux.Settings`) mit Feldern: `libraryFolders: QStringList` (Default `[XDG Pictures, XDG Videos]`), `hideHiddenFolders: bool=true`, `sortMode: int=0` (Smart), `columnCount: int=5` (2–12), `themeMode: int=0` (System/Hell/Dunkel), `logarithmicJumpMarks: bool=false`, `detailsStorageExpanded/detailsExifExpanded: bool=true`.

- [x] **Step 1:** CMake mit `find_package(ECM 6.13)`, `KDEInstallDirs`, `KDECMakeSettings`, `KDECompilerSettings`, `ECMQmlModule`, `ECMAddTests`; Qt-Komponenten Core Gui Quick QuickControls2 Sql Concurrent Test; KF6 Kirigami I18n Config CoreAddons KIO; `pkg_check_modules(EXIV2 REQUIRED exiv2)`. Bibliothek `galgalcore` (static) + Executable `galgal-linux`.
- [x] **Step 2:** `Main.qml`: `Kirigami.ApplicationWindow`, `GlobalDrawer` (bei Breite ≥ 900 px `modal: false`, angeheftet) mit Einträgen Galerie, Favoriten, Papierkorb, Einstellungen (Rest folgt in späteren Meilensteinen); Theme-Umschaltung über `Kirigami.Theme`/`QStyleHints::setColorScheme`.
- [x] **Step 3:** `SettingsPage.qml` (FormCard): Bibliotheksordner (Liste + Hinzufügen per `FolderDialog` + Entfernen), Versteckte Ordner ausblenden, Theme, Logarithmische Sprungmarken.
- [x] **Step 4:** Build + Start prüfen: `cmake -B build -G Ninja && cmake --build build && ./build/bin/galgal-linux` → Fenster mit Seitenleiste; `ctest --test-dir build` → 0 Tests, Exit 0.
- [x] **Step 5:** README (Bauen/Starten), PROGRESS.md (Toolchain, bindende Entscheidungen, Meilenstein-Liste aus Spec §7). Commit `Scaffold: Kirigami app with drawer and settings`.

### Task 2: Smart-Datum und Datenbank

**Files:** Create `src/core/MediaTypes.h`, `MediaDates.{h,cpp}`, `Database.{h,cpp}`, `MediaRepository.{h,cpp}`; Test `tests/tst_mediadates.cpp`, `tests/tst_database.cpp`

**Interfaces – Produces:**
- `enum class MediaType { Photo = 0, Video = 1 };` `enum class SortMode { Smart = 0, ExifTaken = 1, FileCreated = 2, FileModified = 3, Name = 4 };`
- `namespace MediaDates { std::optional<qint64> fromFileName(const QString&, const QDate& today = QDate::currentDate()); std::optional<qint64> fromExif(const QString& value, const QString& offset); qint64 smart(std::optional<qint64> exif, const QString& fileName, qint64 fileMtimeMs); }` (alle Werte Epoch-ms, lokale Zone wenn kein Offset)
- `struct MediaRecord { qint64 id=0; QString path, folder, name; qint64 size=0, mtimeMs=0, ctimeMs=0, birthMs=0; std::optional<qint64> exifTakenMs; qint64 smartMs=0; int width=0, height=0, orientation=1; MediaType type; qint64 durationMs=0; bool favorite=false; std::optional<double> lat, lon; };`
- `class Database { static bool open(const QString& path); static int schemaVersion(); static QSqlDatabase connection(); };` – eine Verbindung pro Thread (Name = Thread-ID), `PRAGMA journal_mode=WAL; foreign_keys=ON`.
- Schema v1: `media(id INTEGER PK, path TEXT UNIQUE NOT NULL, folder, name, size, mtime_ms, ctime_ms, birth_ms, exif_taken_ms, smart_ms, width, height, orientation, media_type, duration_ms, favorite INT DEFAULT 0, latitude, longitude)` + Indizes auf `folder, smart_ms, exif_taken_ms, birth_ms, mtime_ms, name COLLATE NOCASE, favorite`; `trash_records(id PK, original_path, trash_url, trashed_at_ms, media_type, name)`; `schema_version`. Migrationen als geordnete Liste `QList<std::function<bool(QSqlDatabase&)>>`.
- `class MediaRepository { upsert(const MediaRecord&) -> qint64; removeByPaths(const QStringList&); byFolderPrefix(const QString&) -> QHash<QString, MediaRecord> (path→record, für Delta); list(SortMode, bool favoritesOnly) -> QList<MediaRecord>; get(qint64) -> std::optional<MediaRecord>; setFavorite(qint64, bool); updateOrientation(qint64, int); }` – Sortierung immer absteigend nach Datum, bei `Name` aufsteigend `COLLATE NOCASE`; Gleichstand nach `id`.

- [x] **Step 1: Tests schreiben** – `tst_mediadates`: `IMG_20231005_123456.jpg` → 2023-10-05 12:34:56 lokal; `2023-10-05 12.34.56.jpg` → gleich; `IMG-20231005-WA0001.jpg` → 2023-10-05 00:00; `PXL_20240101_000000123.jpg` → 2024-01-01 00:00:00; `1234567890.jpg` → nullopt; Datum übermorgen → nullopt; `fromExif("2023:10:05 12:34:56", "+02:00")` → 10:34:56 UTC; `fromExif("0000:00:00 00:00:00", {})` → nullopt; `smart` fällt der Reihe nach zurück. `tst_database`: frische DB → `schemaVersion()==1`; zweites Öffnen migriert nicht erneut; `upsert` gleicher Pfad aktualisiert statt dupliziert; `list(Smart)` sortiert absteigend nach `smart_ms`; `list(Name)` `b.jpg` vor `C.jpg`.
- [x] **Step 2:** `ctest --test-dir build -R "mediadates|database"` → FAIL (nicht definiert).
- [x] **Step 3:** Implementieren.
- [x] **Step 4:** Tests → PASS.
- [x] **Step 5:** Commit `Core: smart date parsing and SQLite schema v1`.

### Task 3: Metadaten lesen und Bibliotheks-Scanner

**Files:** Create `src/core/MetadataReader.{h,cpp}`, `LibraryScanner.{h,cpp}`, `LibraryWatcher.{h,cpp}`, `tests/data/make-testdata.sh` (erzeugt per `ffmpeg`/`exiv2`-CLI JPEG mit EXIF-Datum+GPS+Orientation 6, PNG, MP4 2 s); Test `tests/tst_scanner.cpp`

**Interfaces:**
- Consumes: `MediaRepository`, `MediaDates`, `MediaType`.
- Produces: `struct ImageMetadata { std::optional<qint64> exifTakenMs; int width=0, height=0, orientation=1; std::optional<double> lat, lon; QList<QPair<QString,QString>> allTags; };` `namespace MetadataReader { ImageMetadata read(const QString& path); }` (exiv2; Videos: Maße/Dauer per `ffprobe -v quiet -print_format json -show_streams -show_format`, `durationMs` in `ImageMetadata` ergänzen).
- Produces: `struct ScanOptions { QStringList roots; bool hideHidden=true; QStringList excludedFolders; };` `struct ScanResult { int added=0, updated=0, removed=0, failed=0; };` `class LibraryScanner { ScanResult scan(const ScanOptions&, std::atomic_bool* cancel=nullptr); ScanResult scanFolder(const QString& folder, const ScanOptions&); };` – Datei gilt als geändert, wenn `size`, `mtime` oder `ctime` abweicht; nur dann wird `MetadataReader` aufgerufen; Schreiben in Transaktionen à 500 Zeilen.
- Produces: `class LibraryWatcher : QObject { void start(const ScanOptions&); signals: void libraryChanged(); };` – KDirWatch rekursiv auf die Wurzeln, Änderungen 1,5 s entprellt → `scanFolder` des betroffenen Ordners.

- [x] **Step 1: Tests schreiben** – `fullScanIndexesAllSupportedFiles` (3 Testdateien + `notes.txt` → 3 Zeilen; JPEG hat exifTaken, lat/lon, orientation 6; MP4 `type==Video`, `durationMs≈2000`); `deltaScanOnlyTouchesChanged` (zweiter Scan → `added=0, updated=0`; `touch` einer Datei mit neuer Zeit → `updated=1`); `removedFilesAreDeleted`; `hiddenFoldersSkipped` (`.privat/a.jpg` nicht indexiert, mit `hideHidden=false` schon); `unreadableAndVanishingFiles` (chmod 000 → `failed=1`, kein Absturz, andere Dateien indexiert); `overlappingRootsAndSymlinkLoop` (Wurzeln `d` und `d/sub`, Symlink `d/sub/loop -> d` → jede Datei genau einmal, Scan endet).
- [x] **Step 2:** FAIL prüfen.
- [x] **Step 3:** Implementieren (Symlinks auf Verzeichnisse nicht verfolgen; Wurzeln vorher kanonisieren und verschachtelte Wurzeln entfernen).
- [x] **Step 4:** PASS.
- [x] **Step 5:** Commit `Core: exiv2 metadata reader, library scanner and watcher`.

### Task 4: Thumbnails

**Files:** Create `src/core/ThumbnailCache.{h,cpp}`, `src/app/ThumbnailImageProvider.{h,cpp}`; Test `tests/tst_thumbnails.cpp`

**Interfaces:**
- Produces: `class ThumbnailCache { explicit ThumbnailCache(const QString& dir); QString cachedPath(const MediaRecord&) const; QImage load(const MediaRecord&, int maxEdge=400); void invalidate(const MediaRecord&); };` – Schlüssel `sha1(path + mtimeMs + size + orientation)`, Datei `<dir>/<ab>/<sha1>.jpg`, JPEG Qualität 85, längste Kante 400 px; Fotos per `QImageReader::setScaledSize` + `setAutoTransform(true)`; Videos per `ffmpeg -ss 1 -i <f> -frames:v 1 -vf scale=400:-2 -f image2 -` (Fallback `-ss 0`); bei Fehler eine Marker-Datei `<sha1>.fail` → Platzhalter, kein erneuter Versuch bis sich der Schlüssel ändert.
- Produces: `ThumbnailImageProvider : QQuickAsyncImageProvider` für `image://thumb/<id>`; eigener `QThreadPool` mit `maxThreadCount = max(2, idealThreadCount/2)`.

- [x] **Step 1: Tests** – `photoThumbnailRespectsOrientation` (JPEG mit Orientation 6, 600×400 → Thumbnail ist hochkant, längste Kante 400); `secondLoadHitsCache` (Datei existiert nach erstem Load, mtime der Cache-Datei unverändert beim zweiten); `videoThumbnailFromFrame`; `brokenFilesGivePlaceholder` (0-Byte-JPEG und abgeschnittenes JPEG → `isNull()==false` Platzhalter, `.fail` existiert, zweiter Aufruf ruft keinen Decoder auf – messbar über `<1 ms`/Zähler-Hook).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Core: thumbnail cache with EXIF rotation and video frames`.

### Task 5: Abschnitte und Rastermodell

**Files:** Create `src/core/Sections.{h,cpp}`, `src/app/MediaGridModel.{h,cpp}`, `src/app/GalleryController.{h,cpp}`; Test `tests/tst_sections.cpp`, `tests/tst_gridmodel.cpp`

**Interfaces:**
- Produces: `struct Section { QString label; int firstIndex; int count; qint64 anchorMs; };` `QList<Section> buildSections(const QList<MediaRecord>&, SortMode, const QDate& today = QDate::currentDate());` – Datumsschlüssel je SortMode (Smart→smartMs, ExifTaken→exifTakenMs sonst smartMs, FileCreated→birthMs, FileModified→mtimeMs); Labels `i18n("Today")`, `i18n("Yesterday")`, Tag als `QLocale().toString(date, "dddd, d. MMMM yyyy")` bis 30 Tage, sonst `"MMMM yyyy"`.
- Produces: `MediaGridModel` Rollen `isHeader, mediaId, label, mediaType, durationMs, favorite, sectionIndex, collapsed, selected`; `Q_INVOKABLE void toggleSection(int sectionIndex)`; `Q_INVOKABLE int rowForSection(int)`; `Q_PROPERTY QVariantList jumpMarks` (`{label, row, isYear}` je Monat, Jahre hervorgehoben); `Q_PROPERTY int sortMode`; `void reload()` (lädt asynchron per `QtConcurrent`, ersetzt per `beginResetModel` nur wenn sich die ID-Liste geändert hat).
- Produces: `GalleryController` (QML-Singleton): `Q_INVOKABLE void rescan()` (F5), `Q_PROPERTY bool scanning`, Auswahl `select(int row, int modifiers)` (Strg = toggle, Shift = Bereich), `selectedIds()`, `clearSelection()`, `setFavorite(QList<qint64>, bool)`.

- [x] **Step 1: Tests** – `tst_sections`: heute/gestern/Tag vor 10 Tagen/vor 40 Tagen → Labels „Today", „Yesterday", Tagesformat, Monatsformat; zwei Bilder gleicher Monat >30 Tage → ein Abschnitt; Name-Sortierung `apfel.jpg, Birne.jpg, _x.jpg` → „A", „B", „#". `tst_gridmodel`: Zeilenanzahl = Medien + Abschnitte; `toggleSection` reduziert Zeilen um die Bilder des Abschnitts und zurück; `jumpMarks` enthält je Monat einen Eintrag, Jahreswechsel mit `isYear=true`; Shift-Auswahl über einen Abschnittskopf hinweg wählt nur Medien.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Gallery: sections, grid model and selection`.

> **Abweichung (umgesetzt):** Auswahl (`select`, `selectedIds`, `clearSelection`) liegt im `MediaGridModel`, nicht im `GalleryController`, damit Galerie- und Favoritenseite je ein eigenes Modell mit eigener Auswahl haben (`favoritesOnly` als Modell-Property). `GalleryController` ist ein normales Objekt (per `qmlRegisterSingletonInstance`), `configure(ScanOptions)` statt direkter Settings-Abhängigkeit; Modelle/Controller liegen in der statischen Bibliothek `galgalapp` (testbar), Registrierung per `qmlRegisterType` in `main.cpp`.

### Task 6: Galerie-UI

**Files:** Create `src/qml/GalleryPage.qml`, `MediaGrid.qml`, `MediaTile.qml`, `TimeJumpScrollbar.qml`, `FavoritesPage.qml`; Modify `src/main.cpp` (Scanner beim Start im Thread, Watcher starten), `Main.qml`

**Interfaces:** Consumes `MediaGridModel`, `GalleryController`, `Settings`, `image://thumb/`.

- [x] **Step 1:** `MediaGrid.qml`: `GridView` mit `cellWidth = width / Settings.columnCount`; Kopfzeilen als volle Breite über ein `ListView` aus Zeilen-Delegates (Zeile = Kopf oder bis zu `columnCount` Kacheln) – damit Köpfe die volle Breite bekommen; Klick auf Kopf → `toggleSection`; Doppelklick auf Kopf reserviert für Tagesfilm (M5, jetzt nichts).
- [x] **Step 2:** `MediaTile.qml`: Thumbnail `asynchronous: true`, `sourceSize` = Kachelgröße, 150 ms Einblenden; Video-Badge mit Dauer `m:ss`; Stern bei Favorit; Auswahlrahmen + Haken.
- [x] **Step 3:** Strg+Mausrad / Strg+Plus/Minus → `Settings.columnCount` ±1 (2–12, app-weit gespeichert); Sortier-Menü in der Kopfleiste (5 Modi, gespeichert); F5 → `rescan()`; Leertaste bei Auswahl → Vorschau (öffnet Viewer und kehrt mit Auswahl zurück); Esc → Auswahl leeren; Rahmenauswahl per Ziehen auf freier Fläche.
- [x] **Step 4:** `TimeJumpScrollbar.qml`: rechte Leiste, Markierungen aus `jumpMarks`, Jahre kontrastreicher, Klick/Ziehen springt zum Abschnittskopf; bei `logarithmicJumpMarks` Abstände logarithmisch nach Alter.
- [x] **Step 5:** Manuell prüfen mit `~/Bilder` (Testlauf: Start, Scrollen, Spaltenzoom, Sortierwechsel, Abschnitt einklappen) und Zeit bis erstes Raster bei vorhandenem Index < 1 s notieren in PROGRESS.md. Commit `Gallery: grid UI, column zoom, sort menu, time-jump scrollbar`.

### Task 7: Viewer, Details und verlustfreies Drehen

**Files:** Create `src/core/FileTimes.{h,cpp}`, `src/core/Rotation.{h,cpp}`, `src/app/ViewerController.{h,cpp}`, `src/qml/ViewerPage.qml`, `ZoomableImage.qml`, `DetailsPanel.qml`, `ExpandableSection.qml`; Test `tests/tst_rotation.cpp`

**Interfaces:**
- Produces: `namespace FileTimes { struct Saved { timespec atime, mtime; }; std::optional<Saved> save(const QString&); bool restore(const QString&, const Saved&); }`
- Produces: `enum class RotateResult { Ok, ReadOnly, Unsupported, Failed };` `RotateResult rotate(const QString& path, bool clockwise, int* newOrientation);` – JPEG/TIFF: EXIF `Exif.Image.Orientation`; PNG/WebP: `Xmp.tiff.Orientation`; HEIC/AVIF/GIF/Videos → `Unsupported`. Reihenfolge im Uhrzeigersinn 1→6→3→8→1 (gespiegelte 2/4/5/7 entsprechend). mtime vor dem Schreiben sichern, danach zurücksetzen; danach `MediaRepository::updateOrientation` + `ThumbnailCache::invalidate`.
- Produces: `ViewerController`: `Q_PROPERTY int currentRow`, `next()/previous()` (überspringt Köpfe, folgt Rastersortierung), `rotate(bool cw)` → Toast bei Fehler, `details()` → `QVariantMap` (Pfad, Größe, Maße, alle EXIF-Paare, kuratierte Liste: Aufnahmedatum, Änderungsdatum, Auflösung, Hersteller/Modell, Belichtung, Blende, ISO, Brennweite).

- [x] **Step 1: Tests** – `rotateCycles` (vier Rechtsdrehungen → Orientierung 6,3,8,1); `mtimePreserved` (mtime vor == nach, auf ns genau); `pngUsesXmpOrientation`; `readOnlyAndUnsupported` (chmod 444 → `ReadOnly`, Datei-Hash + mtime unverändert; HEIC → `Unsupported`).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** UI: `ViewerPage` Vollbild-Seite, Pfeiltasten/Mausrad blättern, Bild per `Image` mit `sourceSize` = Bildschirm×DPR (Vollauflösung beim Zoomen nachladen), Strg+Mausrad/Pinch-Zoom, Pan begrenzt auf Bildkante, Doppelklick zoomt 2,5× um den Klickpunkt (animiert), Nachbarbilder vorladen, Spinner erst nach 250 ms; GIF/animiertes WebP über `AnimatedImage`; Videos zeigen in M1 nur das Thumbnail mit „Abspielen folgt"; Kopfleiste: Zurück, Favorit (F), Löschen (Entf), Drehen (Strg+L/Strg+R), Details (I), F11 Vollbild. `DetailsPanel` als rechtes Seitenpanel, Abschnitte Speicherort (Pfad kopierbar, Größe) und EXIF (kuratiert + „Alle anzeigen"), Auf-/Zu-Zustand in `Settings.details*Expanded`.
- [x] **Step 6:** Commit `Viewer: zoom/pan, details panel, lossless rotation preserving mtime`.

### Task 8: Löschen und Papierkorb

**Files:** Create `src/core/TrashService.{h,cpp}`, `src/qml/DeleteDialog.qml`, `TrashPage.qml`; Modify `GalleryController`, `ViewerController`, `Main.qml`; Test `tests/tst_trash.cpp`

**Interfaces:**
- Produces: `class TrashService : QObject { void trash(const QList<qint64>& ids); void restore(const QList<qint64>& trashRecordIds); void deletePermanently(const QList<qint64>& trashRecordIds); void emptyAll(); signals: void finished(int ok, int failed); void needsPermanentDeleteConfirmation(QList<qint64> ids); };` – `KIO::trash` je Datei; Ziel-URL aus `KIO::CopyJob::copyingDone` in `trash_records` speichern, `media`-Zeile löschen; `KIO::RestoreJob` (`KIO::restoreFromTrash`) zum Wiederherstellen (danach `scanFolder` des Originalordners); `KIO::del` auf die Trash-URL zum endgültigen Löschen. Schlägt `trash` mit `ERR_CANNOT_…`/fehlender Trash-Unterstützung fehl → Signal `needsPermanentDeleteConfirmation` statt Löschen.
- Papierkorb-Liste = `trash_records`, beim Öffnen gegen `trash:/` abgeglichen (in Dolphin geleerte/wiederhergestellte Einträge entfernen).

- [x] **Step 1: Tests** (mit `XDG_DATA_HOME` auf ein Temp-Verzeichnis, damit der echte Papierkorb unberührt bleibt) – `trashAndRestoreRoundTrip` (Datei weg, `trash_records` 1 Zeile, nach Restore Datei am Originalpfad, `media`-Zeile wieder da); `deletePermanentlyRemovesFromTrash`; `externallyEmptiedTrashIsReconciled`; `trashUnavailableAsksForPermanentDelete` (Datei auf einem Pfad, für den KIO keinen Papierkorb anlegen kann – per `XDG_DATA_HOME` auf schreibgeschütztes Verzeichnis simuliert → Signal statt Löschung, Datei existiert noch).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** UI: Entf in Raster/Viewer → `DeleteDialog` (Fall C: „In den Papierkorb verschieben?", Anzahl); Viewer blendet gelöschtes Bild sofort aus und zeigt das nächste (behebt den Handy-Backlog-Fehler „zweimal Löschen"); `TrashPage`: Raster nach `trashed_at`, Auswahl, Wiederherstellen, Endgültig löschen, „Jetzt leeren" mit Bestätigung; Viewer im Papierkorb-Modus (Wiederherstellen/Endgültig statt Favorit/Drehen). Favoriten-Seite: Raster `favoritesOnly`, Aktion „Aus Favoriten entfernen".
- [x] **Step 6:** Commit `Trash: KIO trash with restore, permanent delete and trash view; favorites page`.

> **Abweichungen (umgesetzt, Task 8):** „Jetzt leeren" löscht nur die von galgal in den Papierkorb verschobenen Einträge (nicht den ganzen System-Papierkorb). Die Papierkorb-Ansicht ist ein einfaches Raster (neueste zuerst, ohne Abschnittsköpfe); statt eines Viewer-Papierkorbmodus öffnet Doppelklick eine Vorschau mit Wiederherstellen/Endgültig löschen. Vorschau-Vollbild nur für Dateien im Home-Papierkorb (`trash:/0-…`), sonst das 400-px-Thumbnail. Beim Wiederherstellen geht das Favoriten-Flag verloren (steht nicht in `trash_records`). `restore` ruft `scanFolder` synchron im UI-Thread auf.

### Task 9: Abschluss Meilenstein 1

- [ ] **Step 1:** `ctest --test-dir build --output-on-failure` → alle Tests grün; `cmake --build build` ohne Warnungen aus eigenem Code.
- [ ] **Step 2:** Mit echter Bibliothek starten, Zeiten (Erst-Scan, Start mit Index) und offene Punkte in PROGRESS.md; deutsche Übersetzung ergänzen (`po/de`).
- [ ] **Step 3:** Commit `M1 done: progress notes and German translation`. Danach Plan für Meilenstein 2 (Pakete 4–6: Tags/XMP, Editor, Ordner) schreiben.

---

## Folgemeilensteine (je eigener Plan, beim Erreichen geschrieben)

| M | Pakete (Spec §7) | Inhalt |
|---|---|---|
| 2 | 4, 5, 6 | Tags + XMP-Format (4.1, 4.1a lesen) + Schreibwarteschlange, Editor, Ordner/Baum/Ausschluss/Kamera-Ordner, Galerie-Ordnerfilter, „In Galerie zeigen" |
| 3 | 7, 8 | Nextcloud (Login, WebDAV, Online-Ordner, Desktop-Client-Erkennung), Alben + Collections-Format (4.2) |
| 4 | 9, 10, 11 | Video + Video-Editor, Analyse-Pipeline + Hintergrunddienst (5.13), Suche, Karte |
| 5 | 12, 15 | Duplikate, Backup + systemd, Teilen, Kindermodus, Standard-Viewer, Easter Eggs, Politur/100k |
| 6 | 13 | Handy-App: XMP-Merge, Tags/MWG lesen, Original↔Backup-Abgleich, Alben-Dateien (Repo `../galgal`) |
| 7 | 14 | TV-App: Alben lesen über `collections:`-Freigabe (Repo `../galgal-tv`) |
