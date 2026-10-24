# galgal-linux Meilenstein 2 (Pakete 4–6: Tags + XMP, Editor, Ordner) – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Manuelle Tags, die sofort als XMP (`dc:subject` + `galgal:Tags`) in die Bilddateien wandern und beim Indexieren wieder gelesen werden, ein Bildeditor in voller Auflösung, sowie Ordneransichten (Liste, Baum, Ausschluss, Kamera-Ordner, Ordnerfilter, „In Galerie zeigen").

**Architecture:** Neue Kernklassen in `src/core/` (TagRepository, XmpTags, WriteQueue, ImageEditor, EditSaver, FolderRepository) ohne QML-Abhängigkeit und voll unit-getestet; QML-Brücke wie in M1 über Modelle/Controller in `src/app/` (statische Bibliothek `galgalapp`). Schema v2 (Migration) ergänzt Tag-, Personen- und Warteschlangen-Tabellen; die Datei bleibt die Wahrheit für MANUAL-Tags, die DB ist sofort aktuell und die Dateien folgen über die Schreibwarteschlange.

**Tech Stack:** wie M1 (C++20, Qt 6.8, KF6 6.13, exiv2 0.28, SQLite). Keine neuen Pakete.

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` §4.1, §4.1a (nur Lesen), §5.5, §6 (Editor, Ordner, Tags-Ansicht, Details/Tags); Verhalten der Handy-App: `docs/handy-feature-inventory.md`, `../galgal` (Schwellen/Werte von dort).

## Global Constraints

- Alles aus dem Global-Constraints-Block von M1 gilt weiter (Ziel Debian 13/Qt 6.8/KF6 6.13, `i18n()` für sichtbare Texte, App-ID `org.galgal.linux`, „galgal" klein, Commits nach jedem Task auf Englisch mit Attribution).
- **Bauen nie mit allen Kernen** (8 GB RAM, Sessions wurden wegen Speichermangel beendet): `cmake --build build -j2`, Voll-Rebuilds `-j1` im Hintergrund.
- XMP-Namespace der Handy-App: `https://galgal.app/xmp/1.0/`, Präfix `galgal`. `galgal:Tags` ist eine `rdf:Bag` aus Structs `{galgal:Label, galgal:Confidence?, galgal:AppVersion}`; ein Eintrag **ohne** `Confidence` ist MANUAL, mit `Confidence` AUTO. Format der Handy-App: `../galgal/feature-settings/src/main/kotlin/com/galgal/settings/MetadataWriteUseCase.kt`.
- Manuelle Tags schreibt der PC in `dc:subject` **und** als `galgal:Tags`-Eintrag ohne `Confidence`; AUTO-Tags nur in `galgal:Tags`, nie in `dc:subject`. `lr:hierarchicalSubject` wird nicht geschrieben und nicht angefasst.
- Immer lesen-ändern-schreiben: jedes andere XMP/EXIF der Datei bleibt unangetastet. Dateien dürfen ihre mtime/atime nicht ändern (`FileTimes`). Tags schreiben: JPEG, PNG, WebP, TIFF; HEIC/HEIF/AVIF/GIF/Videos nie (keine Sidecar-Dateien), dort bleiben Tags nur in der DB.
- Tag-Namen: getrimmt, ohne Leerstring, DB-eindeutig `COLLATE NOCASE` (Schreibweise des ersten Vorkommens bleibt), Eingabe wird an `;` getrennt.
- Die Datei ist die Wahrheit für MANUAL-Tags: ein Re-Index ersetzt die MANUAL-Tags eines Bildes durch den Dateiinhalt, AUTO-Tags bleiben. Ausnahme: Hat das Bild einen offenen Eintrag in `write_queue`, bleibt die DB maßgeblich.
- Editor-Reihenfolge der Operationen (fest): Verpixeln (Quellkoordinaten) → Preset → Helligkeit/Kontrast/Sättigung → Stift → Zuschnitt → Drehung. Beim Speichern immer Originalauflösung, Qualität JPEG/WebP 95.

## Review Focus

1. **Ohne Schreibrecht, HEIC, Video, defekte Datei** → Tag bleibt in der DB, kein Absturz, keine Endlos-Wiederholung der Warteschlange, Detailbereich zeigt „Tags nur in galgal gespeichert". Tests in Task 3 (`tst_writequeue::readOnlyIsRetriedThenParked`, `unsupportedIsDroppedNotRetried`).
2. **Andere Programme ändern das XMP** (digiKam/Lightroom-Felder, entferntes Tag) → fremde Felder bleiben erhalten, Entfernen wandert in die DB, offene eigene Änderungen gehen dabei nicht verloren. Tests in Task 1 (`tst_xmptags::foreignXmpIsPreserved`) und Task 2 (`tst_scanner::pendingQueueProtectsManualTags`).
3. **Exotische Tag-Namen** (`;`, `& < > "`, Emoji, Groß-/Kleinschreibung „Urlaub"/„urlaub", Leerzeichen am Rand, 300 Zeichen) → eindeutig, XML-sicher, nichts geht beim Schreiben/Lesen verloren. Tests in Task 0 (`tst_tags::splitAndNormalise`) und Task 1 (`tst_xmptags::roundTripOddNames`).
4. **Editor mit großen/exotischen Bildern** (> 256 MB Qt-Allokationslimit, CMYK/16-Bit/PNG mit Alpha, EXIF-gedreht) → aufrecht gespeichert mit Orientation 1, Fehlschlag (voller/nicht beschreibbarer Ordner) lässt das Original byte-identisch. Tests in Task 6 (`tst_editor::loadUprightHandlesOddFormats`) und Task 7 (`tst_editsave::failedWriteLeavesOriginal`).
5. **Ordner verschwinden, werden ausgeschlossen oder enthalten Leerzeichen/Umlaute** → Ausschluss löscht keine Favoriten/Tags (Zeilen werden nur ausgeblendet), Ordnerbaum und Filter vertragen Sonderzeichen. Tests in Task 9 (`tst_folders::exclusionHidesButKeepsRows`, `specialCharactersInPaths`).

---

## Dateistruktur (neu/geändert)

```
src/core/Database.cpp          Migration v2 (tags, media_tags, media_people, write_queue)
src/core/TagRepository.{h,cpp} Tags je Medium, Zähler, Vorschläge, Umbenennen/Zusammenführen, Farbe
src/core/XmpTags.{h,cpp}       exiv2: dc:subject + galgal:Tags lesen/schreiben, MWG-Gesichtsnamen lesen
src/core/WriteQueue.{h,cpp}    persistente Schreibwarteschlange + Worker-Thread
src/core/MediaRepository.*     MediaFilter (Favoriten, Tag, Mindest-Konfidenz, Ordner), Ordnerausschluss
src/core/LibraryScanner.cpp    XMP-Tags beim Indexieren, Ausschluss ohne Löschen
src/core/ImageEditor.{h,cpp}   Bearbeitungszustand, Undo/Redo, Rendern in voller Auflösung
src/core/EditSaver.{h,cpp}     Speichern (Original ersetzen/Kopie) mit EXIF/XMP-Erhalt
src/core/FolderRepository.*    Ordnerliste mit Cover/Anzahl, Baum
src/app/TagController.*        QML-Brücke Tags
src/app/EditorController.*     QML-Brücke Editor (+ image://editor)
src/app/FolderTreeModel.*      Ordnerbaum mit Checkboxen
src/qml/                       TagChips.qml TagsPage.qml EditorPage.qml EditorCanvas.qml FoldersPage.qml FolderTreePage.qml (+ GalleryPage/DetailsPanel/ViewerPage/Main angepasst)
tests/                         tst_tags tst_xmptags tst_writequeue tst_editor tst_editsave tst_folders tst_tagcontroller (+ Ergänzungen in tst_database, tst_scanner, tst_gridmodel)
```

---

### Task 0: Schema v2 und TagRepository

**Files:** Modify `src/core/Database.cpp`, `tests/tst_database.cpp` (`schemaVersion()==2`); Create `src/core/TagRepository.{h,cpp}`; Test `tests/tst_tags.cpp`

**Interfaces – Produces:**
- Migration v2 (angehängt an die Liste): `tags(id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE, color TEXT)`; `media_tags(media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE, tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE, source INTEGER NOT NULL, confidence REAL, app_version TEXT, PRIMARY KEY(media_id, tag_id))`; `media_people(media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE, name TEXT NOT NULL, PRIMARY KEY(media_id, name))`; `write_queue(id INTEGER PRIMARY KEY, media_path TEXT NOT NULL UNIQUE, attempts INTEGER NOT NULL DEFAULT 0, last_error TEXT, created_ms INTEGER NOT NULL, next_try_ms INTEGER NOT NULL DEFAULT 0)`; Index auf `media_tags(tag_id)`.
- `enum class TagSource { Manual = 0, Auto = 1 };` `struct MediaTag { QString name, color; TagSource source; std::optional<double> confidence; QString appVersion; };` `struct TagCount { QString name, color; int count; qint64 sampleMediaId; };`
- `class TagRepository { static QStringList splitInput(const QString&); QList<MediaTag> tagsOf(qint64) const; void addManual(const QList<qint64>&, const QString& name); void remove(const QList<qint64>&, const QString& name, TagSource = TagSource::Manual); void replaceManual(qint64 mediaId, const QStringList& names); void replaceAuto(qint64 mediaId, const QList<MediaTag>&); QList<TagCount> counts(double minConfidence = 0) const; QStringList suggest(const QString& prefix, int limit = 10) const; QList<qint64> rename(const QString& from, const QString& to); void setColor(const QString& name, const QString& color); QList<qint64> mediaIdsWithTag(const QString& name) const; QStringList peopleOf(qint64) const; void replacePeople(qint64, const QStringList&); };` – `rename` führt bei vorhandenem Zielnamen zusammen und gibt die betroffenen Medien-IDs zurück; ein Medium, das beide Tags hatte, behält den Eintrag mit der höheren Konfidenz.

- [x] **Step 1: Tests** – `tst_database`: frische DB → `schemaVersion()==2`, v1-DB (per Hilfsfunktion nur bis v1 migriert) wird beim Öffnen auf 2 gehoben, Daten bleiben. `tst_tags`: `splitAndNormalise` (`" Urlaub ; urlaub;;Oma "` → `["Urlaub","Oma"]`; 300-Zeichen-Name bleibt ganz; `"a&b;<c>"` → zwei Namen unverändert); `addManualIsCaseInsensitiveAndIdempotent` (`Urlaub` dann `urlaub` → ein Tag, ein `media_tags`-Eintrag, Name bleibt `Urlaub`); `removeOnlyTouchesGivenSource`; `replaceManualKeepsAuto` (Auto-Tag mit Konfidenz 0.8 überlebt `replaceManual(id, {})`); `countsRespectMinConfidence` (Manual zählt immer, Auto nur ab Schwelle); `suggestIsPrefixCaseInsensitive`; `renameMergesAndReturnsAffected`; `cascadeOnMediaDelete` (Medium löschen → `media_tags` leer); `peopleRoundTrip`.
- [x] **Step 2–4:** (Abweichung: `Database::open(path, maxVersion)` als Test-Hook für die v1-Migration; `addManual` nimmt genau einen Namen, `splitInput` macht der Aufrufer; manuell schlägt auto je Medium/Tag) FAIL → implementieren (`tags` ohne Verweise nach `remove` aufräumen, Farbe bleibt bis das Tag verschwindet) → PASS.
- [x] **Step 5:** Commit `Core: schema v2 and tag repository`.

### Task 1: XmpTags – dc:subject, galgal:Tags und MWG lesen/schreiben

**Files:** Create `src/core/XmpTags.{h,cpp}`; Test `tests/tst_xmptags.cpp` (Testbilder JPEG/PNG/WebP/TIFF per `QImage::save` in Temp-Dir, `-fexceptions` wie `tst_rotation`)

**Interfaces – Consumes:** `FileTimes`. **Produces:**
- `struct XmpGalgalTag { QString label; std::optional<double> confidence; QString appVersion; };` `struct XmpTagData { QStringList subjects; QList<XmpGalgalTag> galgalTags; QStringList faceNames; };`
- `enum class XmpWriteResult { Ok, ReadOnly, Unsupported, Failed };`
- `namespace XmpTags { bool supportsWriting(const QString& path); XmpTagData read(const QString& path); QStringList manualTags(const XmpTagData&); XmpWriteResult writeManual(const QString& path, const QStringList& manual, const QString& appVersion); }` – `manualTags` = `subjects` ∪ Labels der `galgalTags` ohne Konfidenz, NOCASE-dedupliziert. `writeManual` setzt `dc:subject` auf `manual`, ersetzt in `galgal:Tags` alle Einträge ohne Konfidenz durch `manual` (AppVersion = `appVersion`), lässt Einträge mit Konfidenz unverändert; leere Mengen entfernen die Schlüssel. Namespace `galgal` per `Exiv2::XmpProperties::registerNs` registrieren. `faceNames` = Namen der `mwg-rs:RegionList`-Einträge mit `Type=Face` (nur lesen). Schreiben: Zeiten sichern/zurücksetzen, schreibgeschützt → `ReadOnly`, nicht unterstützt → `Unsupported`, exiv2-Fehler → `Failed` (Datei unverändert), nie werfen.

- [x] **Step 1: Tests** – `roundTripOddNames` (je Format: `["Urlaub","a;b"…]` geht nicht – Namen mit `& < > " '`, Emoji `🏖️`, Umlaute, 300 Zeichen → `manualTags(read)` gleich, Reihenfolge egal); `mtimePreserved` (ns genau); `foreignXmpIsPreserved` (vorher `Xmp.lr.hierarchicalSubject`, `Xmp.digiKam.TagsList`, `Xmp.xmp.Rating` per exiv2 setzen → nach `writeManual` identisch vorhanden); `autoTagsSurviveManualWrite` (Eintrag mit Konfidenz 0.7 bleibt, taucht nicht in `dc:subject` auf); `removingManualTagRemovesBoth` (`writeManual({"A"})` nach `{"A","B"}` → B weder in `dc:subject` noch `galgal:Tags`); `readsPhoneAppPacket` (Beispielpaket im Format der Handy-App aus `tests/data/phone-xmp.xml` per `exiv2 -i X insert`/`Exiv2::XmpParser::decode` einspielen → Labels, Konfidenz, Gesichter); `readsMwgFaceNames` (Region `Type=Face`, `Name=Oma` plus `Type=Pet` wird ignoriert); `unsupportedAndReadOnly` (`x.heic`, `x.gif`, `x.mp4` → `Unsupported`; chmod 444 → `ReadOnly`, Hash gleich); `brokenFileFails` (`garbage.jpg` → `Failed`).
- [x] **Step 2–4:** FAIL → implementieren (Structs über `Xmp.galgal.Tags[n]/galgal:Label` etc., exiv2-Schlüsselsyntax) → PASS.
- [x] **Step 5:** Commit `Core: XMP tag reading and merging writer`.

### Task 2: Tags und Personennamen beim Indexieren lesen

**Files:** Modify `src/core/LibraryScanner.cpp` (Walker: `XmpTags::read` neben `MetadataReader::read`, außerhalb der Transaktion; nach dem Upsert `TagRepository::replaceManual` / `replacePeople`), `src/core/WriteQueue.h` nur lesend (Tabelle `write_queue` direkt abfragen); Test `tests/tst_scanner.cpp`

**Interfaces – Consumes:** `XmpTags::read/manualTags`, `TagRepository`. **Produces:** Scanner liest XMP nur für geänderte Dateien (ctime-Erkennung aus M1 greift: Schreiben ändert immer ctime), nur für Fotos der unterstützten Formate; Zeilen mit Eintrag in `write_queue` (Pfad) behalten ihre MANUAL-Tags.

- [x] **Step 1: Tests** – `tagsAreReadFromXmp` (`writeManual({"Urlaub","Oma"})` → Scan → `tagsOf` hat beide als Manual); `fileIsTruthOnReindex` (danach `writeManual({"Oma"})` → Rescan → „Urlaub" weg, Auto-Tag aus `replaceAuto` bleibt); `pendingQueueProtectsManualTags` (Eintrag in `write_queue` für den Pfad, Datei extern geändert → Rescan lässt DB-Tags unverändert); `galgalTagsWithConfidenceAreAuto` (Datei mit Konfidenz-Eintrag → Tag mit `source==Auto`, nicht Manual; erscheint nicht in `dc:subject`-Lesepfad); `faceNamesLandInPeople`; `unchangedFileIsNotReread` (zweiter Scan ruft `XmpTags::read` nicht auf – Zähler-Hook wie `ThumbnailCache::decodeCount`).
- [x] **Step 2–4:** (Abweichungen: AUTO-Einträge aus der Datei werden zur DB hinzugefügt, reine DB-AUTO-Tags bleiben; Migration v2 setzt `ctime_ms=0`, damit bestehende Bilder einmal neu gelesen werden; `XmpTags::readCount()` als Test-Hook) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Index: read tags and face names from XMP`.

### Task 3: Persistente Schreibwarteschlange

**Files:** Create `src/core/WriteQueue.{h,cpp}`; Modify `src/app/GalleryController.*` (besitzt die Queue, startet sie), `src/app/Settings.kcfg` (`writeTagsToFiles` Bool, Default true); Test `tests/tst_writequeue.cpp`

**Interfaces – Consumes:** `XmpTags::writeManual`, `TagRepository::tagsOf`, `MediaRepository`. **Produces:**
- `class WriteQueue : public QObject { explicit WriteQueue(QObject* = nullptr); static void enqueue(const QStringList& paths); int processDue(qint64 nowMs); void start(); void stop(); int pendingCount() const; int parkedCount() const; Q_SIGNALS: void progress(int pending, int parked); void unsupported(const QString& path); void idle(); static constexpr int kMaxAttempts = 5; };`
- `enqueue` ist idempotent je Pfad (`INSERT … ON CONFLICT DO NOTHING`, setzt `next_try_ms=0`). `processDue(now)` bearbeitet alle fälligen Zeilen synchron: Medium per Pfad suchen (fehlt → Zeile löschen), aktuelle Manual-Tags aus der DB mit `XmpTags::writeManual` schreiben (AppVersion = `QCoreApplication::applicationVersion()`); `Ok` → Zeile löschen; `Unsupported` → Zeile löschen + Signal `unsupported`; `ReadOnly`/`Failed` → `attempts++`, `last_error`, `next_try_ms = now + 30 s · 2^attempts`, ab `kMaxAttempts` geparkt (`next_try_ms = INT64_MAX`, zählt in `parkedCount`). `start()` startet einen Worker-Thread (Schleife: `processDue(now)`, schlafen bis zur nächsten Fälligkeit oder neuem `enqueue`, Prozessende sauber über `stop()`); beim Start werden offene Zeilen weiterverarbeitet (überlebt Neustart).

- [x] **Step 1: Tests** (Fake-Zeit über den `nowMs`-Parameter) – `enqueueCoalesces` (zweimal derselbe Pfad → 1 Zeile); `writesCurrentDbStateAndDeletesRow`; `readOnlyIsRetriedThenParked` (chmod 444: nach 1. Lauf `attempts==1`, `next_try` in der Zukunft, Lauf mit früherer Zeit tut nichts, nach 5 Fehlern `parkedCount()==1`, Datei byte-identisch); `unsupportedIsDroppedNotRetried` (`.heic` → Signal, Zeile weg); `vanishedMediaDropsRow`; `survivesRestart` (Zeile bleibt in DB, neue `WriteQueue`-Instanz verarbeitet sie); `workerThreadDrainsQueue` (`start()`, 20 Pfade, `idle()` kommt, alle Dateien haben die Tags, `stop()` hängt nicht).
- [x] **Step 2–4:** (Abweichung: `enqueue` setzt bei vorhandenem Pfad `next_try_ms=0, attempts=0` statt nichts zu tun, damit eine erneute Änderung eine geparkte Datei neu versucht; Queue startet in `GalleryController::configure`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Core: persistent XMP write queue with retry and parking`.

### Task 4: TagController, Tags im Detailbereich, Mehrfach-Tagging

**Files:** Create `src/app/TagController.{h,cpp}`, `src/qml/TagChips.qml`; Modify `src/qml/DetailsPanel.qml`, `src/qml/GalleryPage.qml`, `src/qml/ViewerPage.qml`, `src/main.cpp`; Test `tests/tst_tagcontroller.cpp`

**Interfaces – Consumes:** `TagRepository`, `WriteQueue::enqueue`, `GalleryController::notifyChanged`, `XmpTags::supportsWriting`. **Produces:** `class TagController : QObject` (registriert als Singleton `TagController`): `Q_INVOKABLE void addTags(const QList<qint64>& ids, const QString& input)`, `removeTag(const QList<qint64>& ids, const QString& name)`, `renameTag(const QString& from, const QString& to)`, `setColor(const QString& name, const QString& color)`, `QVariantList tagsOf(qint64 id) const` (`{name,color,source,confidence}` je Tag), `QStringList suggest(const QString& prefix) const`, `bool canWriteToFile(qint64 id) const`; Signal `tagsChanged()`. Jede Änderung: DB sofort, danach – nur wenn `Settings.writeTagsToFiles` und das Format `supportsWriting` – `WriteQueue::enqueue(paths)`, dann `GalleryController::notifyChanged()`.

- [x] **Step 1: Tests** – `addTagsSplitsOnSemicolonAndQueues` (3 Medien, `"Urlaub; Oma"` → 2 Tags je Medium, 3 Queue-Zeilen); `heicIsNotQueued`; `setting off does not queue`; `removeQueuesAndDropsOrphanTag`; `renameQueuesAllAffected` (Umbenennen von 40 Medien → 40 Queue-Zeilen, DB sofort aktuell); `mergeKeepsHigherConfidence`.
- [x] **Step 2–4:** (Abweichung: `TagController` kennt `Settings` nicht (liegt nur im Executable), Einstellung kommt per `setWriteToFiles`; `notifyChanged` hängt `main.cpp` an `tagsChanged`; Queue-Status als Properties `queuePending/queueParked`) FAIL → implementieren → PASS.
- [x] **Step 5:** UI: `TagChips.qml` (Chip mit Farbe, bei AUTO Konfidenz als Tooltip, ×-Button; Texteingabe mit `;`-Trennung und Autovervollständigung über `suggest`; Hinweis „Tags nur in galgal gespeichert" wenn `!canWriteToFile`); Abschnitt „Tags" (einklappbar, `Settings.detailsTagsExpanded`) im `DetailsPanel`; Galerie-Aktion „Tags…" bei Auswahl öffnet Dialog (`Kirigami.PromptDialog` mit Textfeld, `T`); Viewer-Aktion „Tags" (`T`) fokussiert das Eingabefeld. Statusleiste: Fortschritt der Schreibwarteschlange („Schreibe Tags in Dateien … n offen", bei geparkten „n Dateien nicht beschreibbar").
- [x] **Step 6:** Commit `Tags: controller, details chips, multi-select tagging`.

### Task 5: MediaFilter und Tags-Ansicht

**Files:** Modify `src/core/MediaRepository.{h,cpp}`, `src/app/MediaGridModel.{h,cpp}`, `src/qml/GalleryPage.qml`, `src/qml/Main.qml`; Create `src/qml/TagsPage.qml`; Test `tests/tst_gridmodel.cpp`, `tests/tst_database.cpp`

**Interfaces – Produces:** `struct MediaFilter { bool favoritesOnly = false; QString tag; double minConfidence = 0; QString folder; /* Ordner samt Unterordnern */ QStringList excludedFolders; };` `QList<MediaRecord> MediaRepository::list(SortMode, const MediaFilter&) const;` (alte Signatur `list(mode, favoritesOnly)` bleibt als Wrapper). `MediaGridModel`: neue `Q_PROPERTY`s `tag`, `minConfidence`, `folder` (lösen `reload()` aus, `favoritesOnly` bleibt). Tag-Filter: Medium hat das Tag als Manual **oder** als Auto mit `confidence >= minConfidence`. `GalleryPage` bekommt `property string tag/folder`, `property real minConfidence`; Titel/Chip zeigt aktive Filter, × entfernt sie.

- [x] **Step 1: Tests** – `tagFilterManualAlwaysAutoByConfidence`; `folderFilterIncludesSubfoldersButNotSiblings` (`/lib/a` vs `/lib/ab`); `filtersCombine` (Favorit + Tag + Ordner); `modelReloadsOnFilterChange`.
- [x] **Step 2–4:** (Zusatz: `TagController::tagCounts` für die Tags-Ansicht; `excludedFolders` im Filter wird erst in Task 9 ausgewertet) FAIL → implementieren → PASS.
- [x] **Step 5:** `TagsPage.qml`: Tag-Blasen nach Häufigkeit (Größe ~ `log(count)`, Farbe des Tags, Vorschaubild von `sampleMediaId`), Klick → `GalleryPage { tag: … }` mit Mindest-Konfidenz-Regler (0–1, Default 0,5; gespeichert in `Settings.tagMinConfidence`) und Ordnerfilter; Navigationseintrag „Tags" in `Main.qml`; Tag-Kontextmenü Umbenennen/Zusammenführen/Farbe.
- [x] **Step 6:** Commit `Tags: gallery filters and tags view`.

### Task 6: ImageEditor (Kern)

**Files:** Create `src/core/ImageEditor.{h,cpp}`; Test `tests/tst_editor.cpp`

**Interfaces – Consumes:** `ImageTransform::applyOrientation`, `MetadataReader::read`. **Produces:**
- `enum class EditPreset { Original, Warm, Cool, Vivid, BlackWhite, Sepia };` `struct Stroke { QColor color; double width; QList<QPointF> points; };` `struct EditState { QRect crop; int rotation = 0; /* 0/90/180/270 im Uhrzeigersinn */ double brightness = 0, contrast = 0, saturation = 0; /* −1…1 */ EditPreset preset = EditPreset::Original; QList<Stroke> strokes; QList<QRect> pixelate; bool operator==(const EditState&) const; };` (Koordinaten in Quellpixeln des aufrecht geladenen Bildes).
- `class ImageEditor { explicit ImageEditor(const QImage& upright); static std::optional<QImage> loadUpright(const QString& path, QString* error); const EditState& state() const; void commit(const EditState&); /* neuer Undo-Schritt, löscht Redo, ignoriert gleiche Zustände */ bool canUndo() const; bool canRedo() const; void undo(); void redo(); QImage render(int maxEdge = 0) const; /* 0 = Originalauflösung */ };`
- `loadUpright`: `QImageReader::setAllocationLimit(1024)` (MB) vor dem Lesen; Orientierung aus dem Index/`MetadataReader` anwenden; Formate Indexed/CMYK/Gray/16-Bit/Alpha → `Format_ARGB32` bzw. `Format_RGB32` (nur wenn kein Alpha); schlägt es fehl oder überschreitet es das Limit → `nullopt` + lesbarer `error`.
- Presets (Startwerte der Handy-App aus `../galgal` übernehmen; Fallback: Warm = R×1.08/B×0.92, Cool = R×0.92/B×1.08, Vivid = Sättigung +0.35/Kontrast +0.1, BlackWhite = Luma, Sepia = Standardmatrix), Helligkeit additiv, Kontrast um 128, Sättigung über HSL.

- [x] **Step 1: Tests** – `cropAndRotateDimensions` (600×400, Crop 100×50, Rotation 90 → 50×100); `brightnessRaisesPixel` (grau 100 + 0.2 → ≈ 151 ±2); `blackWhiteGivesEqualChannels`; `pixelateMakesBlocksUniform` (Gradient, Rechteck 40×40 → alle Pixel eines 8×8-Blocks gleich, außerhalb unverändert); `strokeDrawsExactColorAfterAdjustments` (Pinselpixel behält `#ff0000` trotz Preset Sepia); `orderIsFixed` (Pixelate vor Preset: Block hat Sepia-Ton); `undoRedoStack` (commit A, B → undo → A → redo → B; commit nach undo löscht Redo; gleicher Zustand ist kein Schritt); `renderDownscalesWithMaxEdge`; `loadUprightHandlesOddFormats` (Orientation-6-JPEG → hochkant; 16-Bit-PNG, Gray-PNG, PNG mit Alpha → `hasAlphaChannel` bleibt; 20000×20000 Graustufen-PNG (400 MP) → `nullopt` mit Meldung statt Absturz; Datei mit Müll → `nullopt`).
- [x] **Step 2–4:** (Abweichungen: Presets und Skalen exakt wie Handy-App `ColorAdjustments.kt` – Helligkeit ±128 statt ±255, daher Test `brightnessRaisesPixel` erwartet 126 statt 151; Zuschnitt wird zuerst angewendet, weil alle Pixeloperationen damit vertauschen; Verpixeln-Blockgröße = max(8, lange Kante/125), Blockmittelwert) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Core: image editor with fixed pipeline and undo/redo`.

### Task 7: EditSaver

**Files:** Create `src/core/EditSaver.{h,cpp}`; Test `tests/tst_editsave.cpp` (`-fexceptions`)

**Interfaces – Consumes:** `FileTimes`, `Rotation` (exiv2-Muster), `XmpTags`. **Produces:** `enum class SaveMode { ReplaceOriginal, SaveCopy };` `struct SaveResult { enum Status { Ok, ReadOnly, Unsupported, Failed } status; QString path; QString error; };` `SaveResult saveEdited(const QString& originalPath, const QImage& edited, SaveMode mode);`
- Ablauf: in temporäre Datei im selben Ordner (`.<name>.galgal-tmp.<ext>`) schreiben (JPEG/WebP Qualität 95, PNG, TIFF), EXIF/XMP/ICC des Originals per exiv2 hineinkopieren – `Exif.Image.Orientation` = 1, `Exif.Photo.PixelXDimension/YDimension` und Thumbnail-Daten aktualisieren bzw. entfernen, `DateTimeDigitized`/GPS/Kamera/XMP-Tags bleiben –, dann atomar per `rename` ersetzen (Replace) bzw. unter neuem Namen anlegen (Copy). Replace: mtime/atime des Originals wiederherstellen. Copy: Name `<name>_edit.<ext>`, bei Kollision `_edit2`, `_edit3`…; mtime = jetzt (Ruling: Kopie ist eine neue Datei), EXIF-Aufnahmedatum bleibt. Format ohne Schreibpfad (HEIC/HEIF/AVIF/GIF): Replace → `Unsupported`, Copy → als JPEG `<name>_edit.jpg`. Jeder Fehler räumt die temporäre Datei auf und lässt das Original unverändert. Nach dem Speichern wird das Ergebnis über den Scanner indexiert (UI ruft `GalleryController::rescan()`).

- [x] **Step 1: Tests** – `replaceKeepsExifGpsXmpAndMtime` (Quelle: Orientation 6, DateTimeDigitized, GPS, `writeManual({"Oma"})`, mtime 2020 → danach `MetadataReader::read` liefert gleiche Zeit/GPS, `orientation==1`, `XmpTags::read` Tag „Oma", mtime ns-genau gleich, Bildmaße wie `edited`); `copyNamingAndTimes` (`_edit`, dann `_edit2`; Original unverändert); `heicReplaceUnsupportedCopyBecomesJpeg`; `readOnlyReplaceFails` (chmod 444 → `ReadOnly`, Hash gleich); `failedWriteLeavesOriginal` (Ordner nicht beschreibbar → `Failed`, Original byte-identisch, keine `.galgal-tmp`-Reste); `pngWithAlphaKeepsAlpha`.
- [x] **Step 2–4:** (Zusatz: strukturelle TIFF-/Thumbnail-Tags werden nicht kopiert; Kopie legt per `link()` an, überschreibt nie; Ersetzen folgt Symlinks; zusätzliche Tests `failedMetadataLeavesOriginal`, `tiffAndWebpRoundTrip`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Core: save edited images preserving metadata`.

### Task 8: Editor-Oberfläche

**Files:** Create `src/app/EditorController.{h,cpp}`, `src/qml/EditorPage.qml`, `src/qml/EditorCanvas.qml`; Modify `src/qml/ViewerPage.qml` (Aktion „Bearbeiten", `Ctrl+E`, deaktiviert für Videos), `src/main.cpp` (`image://editor/<revision>`), `src/qml/Main.qml`; Test `tests/tst_editorcontroller.cpp`

**Interfaces – Consumes:** `ImageEditor`, `EditSaver`. **Produces:** `EditorController : QObject` (QML-Typ): `Q_PROPERTY(qint64 mediaId)`, `bool canUndo/canRedo`, `bool dirty`, `int revision` (bumpt bei jeder Änderung, URL `image://editor/<revision>` liefert `render(maxEdge = Vorschaugröße)`), `Q_INVOKABLE void load(qint64 mediaId)`, `setCrop(QRectF fraction)`, `rotate(bool cw)`, `setAdjust(double brightness, double contrast, double saturation)`, `setPreset(int)`, `addStroke(QColor, double width, QVariantList points)`, `addPixelate(QRectF fraction)`, `undo()`, `redo()`, `save(bool replaceOriginal)`; Signale `saved(QString path)`, `failed(QString message)`. Brüche (`fraction`) sind relativ zum aufrechten Quellbild.

- [x] **Step 1: Tests** – `loadFailureEmitsMessage`; `fractionsMapToSourcePixels`; `sliderDragCommitsOneUndoStep` (`setAdjust` mehrfach mit gleicher `gesture`-ID → ein Schritt); `saveReplaceWritesAndEmitsSaved`; `saveCopyDoesNotTouchOriginal`; `undoAfterSaveStillWorks`.
- [x] **Step 2–4:** (Abweichungen: Zeichen-/Verpixeln-Koordinaten sind Quell-Brüche, QML rechnet mit `viewToSource` um; Vorschau synchron über `image://editor` (Zustand liegt im GUI-Thread); `ImageEditor::amend/renderState` für Gesten und Live-Vorschau; Bild-Stempel enthält jetzt die Dateigröße, damit „Original ersetzen“ (mtime bleibt) keine alte Kachel zeigt) FAIL → implementieren → PASS.
- [x] **Step 5:** UI: `EditorPage` mit Werkzeugleiste (Zuschneiden mit Seitenverhältnis-Presets frei/1:1/4:3/16:9/3:2, Drehen ±90°, Anpassen mit drei Reglern, Presets Original/Warm/Kühl/Vivid/S-W/Sepia, Stift mit Farbwahl und Strichstärke, Verpixeln-Rechteck mit Live-Vorschau), Rückgängig/Wiederholen (`Ctrl+Z`/`Ctrl+Shift+Z`), Speichern-Dialog „Original ersetzen" / „Als Kopie speichern" / Verwerfen bei ungespeicherten Änderungen; während des Ziehens Vorschau in Anzeigegröße, nach dem Loslassen `commit`. Nach Erfolg: Ordner neu scannen, Viewer zeigt die neue Datei.
- [x] **Step 6:** Manuell prüfen (Screenshot-Check je Werkzeug, Ergebnis mit `exiv2 -pa` und Bildbetrachter gegenprüfen) und in `PROGRESS.md` festhalten, was nicht bedienbar getestet werden konnte. Commit `Editor: crop, rotate, adjust, presets, pen, pixelate with undo/redo`.

### Task 9: Ordner-Kern, Ausschluss, Kamera-Ordner, „In Galerie zeigen"

**Files:** Create `src/core/FolderRepository.{h,cpp}`, `src/app/FolderTreeModel.{h,cpp}`; Modify `src/core/MediaRepository.cpp` (Ausschluss in `list`), `src/core/LibraryScanner.cpp` (ausgeschlossene Ordner nicht betreten **und** ihre Zeilen nicht löschen), `src/app/Settings.kcfg` (`excludedFolders` StringList, `cameraFolder` String), `src/app/GalleryController.*` (Optionen aus Settings), `src/qml/GalleryPage.qml` (`showMedia(id)`); Test `tests/tst_folders.cpp`

**Interfaces – Produces:** `struct FolderInfo { QString path, name; int count; qint64 coverMediaId; };` `class FolderRepository { QList<FolderInfo> folders(const MediaFilter& = {}) const; /* direkte Ordner mit Medien, Cover = neuestes Medium (smart_ms), sortiert nach Name NOCASE */ int countRecursive(const QString& path) const; };` `FolderTreeModel : QAbstractItemModel` (Rollen `name`, `path`, `count` (rekursiv), `checkState` (Qt::Checked/PartiallyChecked/Unchecked = sichtbar/teils/ausgeschlossen), `isRoot`) mit `Q_INVOKABLE void setExcluded(const QModelIndex&, bool)` (schreibt `Settings.excludedFolders` als oberste ausgeschlossene Pfade, stößt `GalleryController::rescan()` an). Ausschluss ist **Ausblenden**: `MediaRepository::list` und `FolderRepository` lassen Zeilen unter `excludedFolders` weg, der Scanner betritt sie nicht, löscht ihre Zeilen aber nicht (Favoriten/Tags bleiben beim Wiedereinschließen). `GalleryPage.showMedia(qint64 id)`: Filter zurücksetzen, aufgeklappten Abschnitt sicherstellen, per `GridRowsModel::layoutRowForGridRow` scrollen, Medium auswählen. Kamera-Ordner: Setting `cameraFolder` (Default: erster Bibliotheksordner, dessen Pfad `DCIM` oder `Camera` enthält, sonst leer).

- [x] **Step 1: Tests** – `foldersCountCoverAndSort` (Umlaute/Leerzeichen im Namen, NOCASE-Sortierung, Cover = neuestes); `treeCountsAreRecursiveAndCheckStateIsPartial`; `exclusionHidesButKeepsRows` (Favorit + Tag in `/lib/privat`; ausschließen → nicht in `list`/`folders`, Zeilen noch da; `rescan` löscht sie nicht; wieder einschließen → Favorit und Tag sichtbar); `specialCharactersInPaths` (`/lib/Kinder & Urlaub 100%/Ärger`, Filter und Prefix-Abfrage finden genau diese Zeilen); `nestedExclusionStoresTopmostOnly`; `watcherIgnoresExcluded` (`scanFolder` in ausgeschlossenem Ordner → leeres Ergebnis).
- [x] **Step 2–4:** (Zusatz: `FolderTreeModel` kennt `Settings` nicht, `excludedFolders` ist Property und `main.cpp` verbindet sie mit `Settings`; `MediaGridModel::revealMedia`/`excludedFolders`; Kamera-Ordner-Vorschlag `FolderRepository::guessCameraFolder` (meiste Medien) und in `main.cpp` gesetzt; Einschließen eines Unterordners unter ausgeschlossenem Elternordner schließt dessen Geschwister aus) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Folders: repository, tree model, exclusion that hides instead of deleting`.

### Task 10: Ordner-Oberfläche und Navigation

**Files:** Create `src/qml/FoldersPage.qml`, `src/qml/FolderTreePage.qml`; Modify `src/qml/Main.qml` (Seitenleiste: Galerie, Kamera-Ordner, Favoriten, Ordner, Ordnerbaum, Tags, Papierkorb, Einstellungen), `src/qml/SettingsPage.qml` (Kamera-Ordner wählen, Ordnerausschluss-Hinweis, „Tags in Dateien schreiben"), `src/qml/ViewerPage.qml` („In Galerie zeigen", `Ctrl+G`), `src/qml/GalleryPage.qml` (Ordnerfilter-Chip); `po/`

**Interfaces – Consumes:** `FolderRepository`, `FolderTreeModel`, `MediaFilter`, `GalleryPage.showMedia`.

- [x] **Step 1:** `FoldersPage`: Kacheln oder Liste (Umschalter, gespeichert in `Settings.folderViewTiles`) mit Cover (`image://thumb/<coverMediaId>`), Name, Anzahl; Klick → `GalleryPage { folder: path }`. `FolderTreePage`: Baum mit Checkboxen (Teilzustand), Wurzeln = Bibliotheksordner, Zahl je Knoten. „Kamera-Ordner": `GalleryPage { folder: Settings.cameraFolder }` bzw. Platzhalter mit Link zu den Einstellungen.
- [x] **Step 2:** `ViewerPage`-Aktion „In Galerie zeigen": schließt den Viewer, wechselt zur ungefilterten Galerie und ruft `showMedia(id)`.
- [x] **Step 3:** Manuell prüfen (synthetische Bibliothek im isolierten XDG-Profil wie in `PROGRESS.md`): Ordnerliste, Baum, Ausschließen/Einschließen, Kamera-Ordner, „In Galerie zeigen", Ordnerfilter-Chip; Ergebnis und nicht prüfbare Interaktionen in `PROGRESS.md`.
- [x] **Step 4:** Commit `Folders: folders page, tree with exclusion, camera folder, show in gallery`.

### Task 11: Abschluss Meilenstein 2

- [x] **Step 1:** Voll-Build im Hintergrund mit `-j1`, danach `ctest --test-dir build --output-on-failure` → alle grün, keine Warnungen aus eigenem Code.
- [x] **Step 2:** Neue Strings extrahieren (`xgettext`-Aufruf aus `PROGRESS.md`), `po/de/galgal-linux.po` ergänzen, `msgfmt -c` ohne Fehler.
- [x] **Step 3:** Mit synthetischer Bibliothek (2500 Bilder): Zeit für Erst-Scan **mit** XMP-Lesen und für 500 Tag-Schreibvorgänge über die Queue messen, in `PROGRESS.md` notieren; `PROGRESS.md` aktualisieren.
- [x] **Step 4:** Commit `M2 done: progress notes and German translation`. Danach frischen Reviewer über M2 schicken, Befunde beheben, Plan für Meilenstein 3 (Pakete 7–8: Nextcloud, Alben) schreiben.

---

## Folgemeilensteine

Siehe Tabelle am Ende von `2026-10-24-m1-gallery-viewer.md` (M3–M7 unverändert).
