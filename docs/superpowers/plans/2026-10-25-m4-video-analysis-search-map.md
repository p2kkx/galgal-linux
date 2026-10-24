# galgal-linux Meilenstein 4 (Pakete 9–11: Video, Analyse-Pipeline, Suche, Karte) – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Videos abspielen, listen und schneiden (auch aus Nextcloud), eine Analyse-Pipeline (Gesichter → Personen, Auto-Tags, OCR) die in der App und als Hintergrunddienst läuft, Volltextsuche über Tags/OCR/Personen und eine Karte mit Bildschirm-Clustering.

**Architecture:** Wie M1–M3: Kernklassen in `src/core/` ohne QML, voll unit-getestet, QML-Brücken in `src/app/`. Alle ML-Schritte hinter kleinen Schnittstellen (`FaceDetector`, `FaceEmbedder`, `ImageClassifier`, `OcrEngine`), die Orchestrierung (`AnalysisPipeline`) wird mit Fakes getestet; die echten OpenCV-/Tesseract-Implementierungen laden Modelle aus einem Modellordner und sind ohne Modelle schlicht „aus“. Videos spielen über QtMultimedia; Cloud-Videos über einen lokalen Loopback-Proxy, der die Authentifizierung und `Range`-Anfragen übernimmt. Schneiden/Zuschneiden läuft über die `ffmpeg`-CLI.

**Tech Stack:** wie M3 plus QtMultimedia, QtLocation/QtPositioning, OpenCV 4.10 (`dnn`, `objdetect`, `imgcodecs`), Tesseract (libtesseract + `deu`/`eng` tessdata), SQLite FTS5 (in Qts SQLite vorhanden, geprüft), `ffmpeg`/`ffprobe`, systemd-User-Units.

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` §3, §4.1/4.1a (AUTO-Tags nur per Knopf, Personennamen als MWG), §5.13 (Hintergrunddienste), §6 (Video, Suche, Karte, Personen, Tags-Ansicht, Analyse-Pipeline); Verhalten der Handy-App: `docs/handy-feature-inventory.md` (Abschnitte Video, Search, Map, People, Background analysis), Kotlin in `../galgal` (`feature-facetag/...`).

## Global Constraints

- Alles aus den Global Constraints von M1–M3 gilt weiter (Qt 6.8/KF6 6.13, `i18n()`, App-ID `org.galgal.linux`, „galgal" klein, Commits nach jedem Task auf Englisch mit Attribution, `-j2`/`-j1`-Bauregel, Tests nie auf echten Nutzerdaten, nie gegen das echte Nextcloud).
- **Modelle sind keine Quelltext-Bestandteile:** kein Modell wird eingecheckt. Der Modellordner ist `~/.local/share/galgal-linux/models/` (Einstellung überschreibbar); `scripts/fetch-models.sh` lädt YuNet (`face_detection_yunet_2023mar.onnx`), SFace (`face_recognition_sface_2021dec.onnx`, beide opencv_zoo) und EfficientNet-Lite0-ONNX; der Nutzer führt das Skript selbst aus (Netzzugriff, Lizenz Apache-2.0 jeweils im Skript vermerkt). Fehlt ein Modell, ist der Schritt „Aus" und die Oberfläche sagt es – nie ein Absturz.
- Tests, die ein echtes Modell brauchen, überspringen sich (`QSKIP`), wenn es fehlt; die Orchestrierung wird immer mit Fakes getestet. Test-Gesichtsbilder gibt es nicht im Repo: Detektor/Embedder werden gegen synthetische Bilder nur auf „läuft ohne Absturz, liefert vernünftige Formen" geprüft.
- Schwellen: Gesichts-Cosine-Ähnlichkeit für SFace ≥ **0.363** (Wert der opencv_zoo-Dokumentation; die Handy-App nutzt 0.6 mit FaceNet – andere Modellfamilie, Embeddings sind nicht austauschbar und werden nicht geteilt), maximal **5** Klassifikations-Ergebnisse je Bild, Mindest-Konfidenz für Auto-Tags beim Speichern **0.1**, Anzeige per Regler (Task 11).
- Analyse-Prozess: höchstens **1 Rechenkern** (OpenCV `cv::setNumThreads(1)`, Tesseract `OMP_THREAD_LIMIT=1`), Hintergrunddienst `CPUQuota=100%`, `Nice=19`, `IOSchedulingClass=idle`; läuft die App selbst, übernimmt sie die Arbeit nicht doppelt (Sperrdatei im Datenordner + SQLite-WAL).
- Auto-Tags und Gesichter schreiben **nichts** in Dateien, solange der Nutzer nicht „Jetzt schreiben" drückt (Spec 4.1); Personennamen gehen als MWG-Regionen, Auto-Tags nur in `galgal:Tags` (mit `Confidence`).
- Fehler bei einem Bild (kaputte Datei, Netzfehler, Modellfehler) stoppen die Analyse nie; sie landen im Protokoll mit Bild-ID.

## Review Focus

1. **Kaputte/exotische Dateien in der Analyse** (0-Byte-JPEG, 400-MP-PNG, CMYK, animiertes GIF, Datei verschwindet mitten im Lauf, Cloud-Bild nicht ladbar) → Fehler im Protokoll, nächstes Bild läuft, kein Absturz, kein Endlos-Wiederholen. Tests in Task 9 (`tst_pipeline::oneBadImageDoesNotStopTheRun`, `brokenAndHugeFilesAreLogged`).
2. **Zwei Prozesse gleichzeitig** (App + Hintergrunddienst, zwei Dienste) → nur einer arbeitet, SQLite bleibt konsistent, die Sperre überlebt keinen Absturz (veraltete Sperrdatei wird erkannt). Tests in Task 10 (`tst_analysislock`).
3. **Personen:** Umbenennen auf einen vorhandenen Namen führt nach Rückfrage zusammen, Zusammenführen verliert keine Gesichter, verwaiste Cluster verschwinden, gelöschte Bilder nehmen ihre Gesichter mit; Namen mit `;`, Emoji, Groß/Klein. Tests in Task 8 und 11.
4. **Cloud-Video und Netz:** Proxy bei Server weg/401/Range jenseits der Dateigröße/abgebrochenem Player → kein hängender Thread, kein offener Port nach dem Schließen, Authorization nie im Klartext in Logs oder an Dritte. Tests in Task 1.
5. **Suche und Karte mit Sonderfällen:** Suchbegriffe mit FTS5-Syntax (`"`, `*`, `OR`, `-`, Klammern), Umlaute/Akzente, leere Anfrage, 100 000 Zeilen; Bilder ohne/mit absurden GPS-Werten (0/0, Pole, ±180°), Cluster an Datumsgrenze. Tests in Task 12 und 13.

---

## Dateistruktur (neu/geändert)

```
src/core/Database.cpp                  Migration v6 (Analyse), v7 (FTS, ocr)
src/core/CloudVideoProxy.*             Loopback-Proxy mit Auth + Range für Cloud-Videos
src/core/VideoThumbnails.*             Sidecar `.thumb_<video>.jpg` lesen/erzeugen
src/core/VideoExporter.*               ffmpeg: Schneiden + Zuschneiden
src/core/FaceRepository.*              Gesichter, Personen, Cluster
src/core/AnalysisSteps.h               Schnittstellen FaceDetector/FaceEmbedder/ImageClassifier/OcrEngine
src/core/OpenCvSteps.*                 YuNet, SFace, EfficientNet-Lite (ONNX) über OpenCV DNN
src/core/TesseractOcr.*                OCR (deu+eng)
src/core/ModelLocator.*                Modellordner, Verfügbarkeit
src/core/FaceClustering.*              Cosine-Clustering, Zusammenführen
src/core/AnalysisPipeline.*            Orchestrierung, Protokoll, Bedingungen
src/core/AnalysisLock.*                Sperrdatei
src/core/ServiceUnits.*                systemd-User-Units schreiben/lesen
src/core/SearchIndex.*                 FTS5
src/core/MapClustering.*               Bildschirm-Clustering (rein rechnerisch)
src/core/GpsWriter.*                   GPS in EXIF + DB
src/app/AnalysisController.* PersonsModel.* LogModel.* SearchController.* MapController.* VideoController.*
src/qml/                               VideosPage, VideoPlayer, VideoEditorPage, PersonsPage, AnalysisSettings, LogPage, SearchPage, MapPage
src/main.cpp                           --analyze (headless)
scripts/fetch-models.sh                Modelle laden (vom Nutzer auszuführen)
tests/                                 tst_cloudvideoproxy tst_videothumbs tst_videoexport tst_faces tst_steps tst_clustering tst_pipeline tst_analysislock tst_serviceunits tst_search tst_mapclustering tst_gps
```

---

### Task 0: Videos-Ansicht

**Files:** Modify `src/core/MediaRepository.{h,cpp}` (`MediaFilter.type`), `src/app/MediaGridModel.*` (Property `mediaType`), `src/qml/GalleryPage.qml`, `Main.qml`; Create `src/qml/VideosPage.qml` (nur `GalleryPage { mediaType: 1 }`); Test `tests/tst_database.cpp`, `tests/tst_gridmodel.cpp`

**Interfaces – Produces:** `MediaFilter::std::optional<MediaType> type;` (SQL `media_type = :type`), `MediaGridModel` Q_PROPERTY `mediaType` (−1 = alle). Seitenleiste „Videos".

- [x] **Step 1: Tests** – `typeFilterShowsOnlyVideos` (Fotos und Videos gemischt, auch Cloud-Zeilen), `gridModelMediaTypeProperty` (Setzen lädt neu).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Videos: filter and videos page`.

### Task 1: CloudVideoProxy

**Files:** Create `src/core/CloudVideoProxy.{h,cpp}`; Test `tests/tst_cloudvideoproxy.cpp`

**Interfaces – Consumes:** `WebDavClient`-Zugangsdaten über Factory, `FakeNextcloud`. **Produces:** `class CloudVideoProxy : QObject { CloudVideoProxy(std::function<std::unique_ptr<WebDavClient>()> clientFactory, QObject* = nullptr); QUrl urlFor(const QString &remotePath); /* http://127.0.0.1:<port>/<token>/<name> */ void closeAll(); int openPorts() const; };` Der Proxy lauscht nur auf `127.0.0.1` (Port 0, zufällig), vergibt je Aufruf ein unratbares Token, antwortet auf `GET`/`HEAD` mit `Range` (206/200, `Accept-Ranges`, `Content-Length`/`Content-Range`, `Content-Type` nach Endung) und holt die Bytes per `WebDavClient::getRange`; die Dateigröße kommt aus `stat`/Listing. Alle anderen Methoden → 405, unbekanntes Token → 404, Server weg → 502, 401 → 502 mit klarer Meldung nur im Log (ohne Zugangsdaten).

- [x] **Step 1: Tests** – `rangeRequestsAreForwarded` (Player-ähnliche Anfragen `bytes=0-99`, `bytes=1000-`, Suffix `-500`; Antwort entspricht den Server-Bytes), `headReportsSize`, `unknownTokenIs404AndOtherMethods405`, `serverOfflineAnd401Give502NotAHang` (Zeitlimit < 5 s), `rangeBeyondEndIs416`, `onlyLoopback` (Verbindung über eine andere lokale Adresse scheitert; der Listener ist `127.0.0.1`), `closeAllReleasesThePort`, `authorizationNeverLeavesTheProxy` (Anfrage ohne Authorization-Header funktioniert, der Fake sieht die Basic-Auth; Antwortheader enthalten keine Zugangsdaten), `manyParallelRangeRequests` (20 gleichzeitig, kein Deadlock).
- [x] **Step 2–4:** (Zusatz: Dateigröße per `Range 0-0`-Probe (Content-Range), Antwort ohne Range streamt in 1-MB-Stücken, Abbruch durch den Player stoppt das Nachladen; zusätzlicher Test `withoutRangeTheWholeFileIsServed`) FAIL → implementieren (eigener Worker-Thread je Verbindung, QTcpServer im Hauptthread des Proxys) → PASS.
- [x] **Step 5:** Commit `Video: loopback proxy for cloud videos`.

### Task 2: Video-Thumbnails (Sidecar)

**Files:** Create `src/core/VideoThumbnails.{h,cpp}`; Modify `src/core/CloudThumbnails.cpp`, `src/core/CloudOps.cpp`; Test `tests/tst_videothumbs.cpp`

**Interfaces – Consumes:** `CloudVideoProxy`, `ffmpeg`. **Produces:** `class VideoThumbnails { VideoThumbnails(CloudVideoProxy*, std::function<std::unique_ptr<WebDavClient>()>); QImage frameFromFile(const QString &path, int maxEdge = 400); /* ffmpeg bei 1 s, sonst 0 s, wie ThumbnailCache */ QImage frameFromCloud(const MediaRecord &videoRow, int maxEdge = 400); /* ffmpeg über den Proxy */ bool createSidecar(const MediaRecord &videoRow); /* Frame holen, als `.thumb_<name>.jpg` hochladen (If-None-Match) */ };` `CloudThumbnails::thumbnail` für Video-Zeilen: Sidecar lesen (wie M3), fehlt er → `createSidecar` (nur wenn erlaubt: Einstellung „Video-Vorschauen in Nextcloud ablegen", Standard **an**, wie Handy), Ergebnis cachen; `CloudOps::remove` löscht den Sidecar mit (M3 vorhanden, hier mit Test abgesichert).

- [x] **Step 1: Tests** (Testvideo per `ffmpeg -f lavfi -i testsrc=duration=2:size=320x240:rate=10` im Temp-Dir) – `localFrameHasRequestedSize`, `cloudFrameThroughProxy`, `sidecarIsCreatedOnceAndThenRead`, `noUploadWhenSwitchedOff`, `brokenVideoGivesNullAndNoSidecar`, `sidecarGoesWithTheVideo`.
- [x] **Step 2–4:** (Abweichungen: ffmpeg wird mit Event-Loop statt `waitForFinished` abgewartet (damit Proxy/Fake-Server im selben Thread weiterlaufen); `ThumbnailCache::decodeVideo` delegiert an `VideoThumbnails::frameFromFile`, Bild wird nie über die Videogröße hinaus vergrößert; `CloudThumbnails::setVideoThumbnails/setCreateSidecars` (Standard an); ohne Schalter wird das Bild trotzdem angezeigt, nur nicht hochgeladen) FAIL → implementieren → PASS (Tests überspringen sich ohne `ffmpeg`).
- [x] **Step 5:** Commit `Video: thumbnails and cloud sidecars`.

### Task 3: Video-Player

**Files:** Create `src/app/VideoController.{h,cpp}`, `src/qml/VideoPlayer.qml`; Modify `src/qml/ViewerPage.qml`, `src/app/ViewerController.*`, `src/main.cpp`, `CMakeLists.txt` (Qt6 Multimedia); Test `tests/tst_videocontroller.cpp`

**Interfaces – Produces:** `VideoController : QObject`: `Q_INVOKABLE QUrl sourceFor(qint64 mediaId)` (lokal `file://`, Cloud → `CloudVideoProxy::urlFor`), `Q_PROPERTY(bool playbackAvailable)` (QtMultimedia-Backend vorhanden), `static constexpr int kSeekStepMs = 5000`. `VideoPlayer.qml`: `MediaPlayer` + `VideoOutput`, Leertaste Abspielen/Pause, `Shift+Links/Rechts` ±5 s, Taste `S` schaltet 2×-Geschwindigkeit, Zoom/Pan wie `ZoomableImage`, `F11` Vollbild, Positionsleiste, Fehlermeldung statt Absturz bei nicht abspielbaren Dateien.

- [x] **Step 1: Tests** – `localAndCloudSources`, `cloudSourceNeedsAnAccount` (ohne Konto leere URL + Meldung), `seekClamps` (Hilfsfunktion `clampSeek(pos, delta, duration)` für 0 und Ende).
- [x] **Step 2–4:** (Abweichungen: `playbackAvailable` entfällt – Fehler zeigt der Player selbst; `NextcloudController::videoProxy()` besitzt den Proxy und schließt ihn beim Trennen; Tastenkürzel Leertaste = Abspielen (bei Videos), Umschalt+Pfeile = ±5 s, `S` = 2×) FAIL → implementieren → PASS.
- [x] **Step 5:** QML wie beschrieben; Sichtprüfung mit einem lavfi-Testvideo (Screenshot), Rest in `PROGRESS.md`.
- [x] **Step 6:** Commit `Video: player in the viewer`.

### Task 4: VideoExporter (Schneiden + Zuschneiden)

**Files:** Create `src/core/VideoExporter.{h,cpp}`; Test `tests/tst_videoexport.cpp`

**Interfaces – Produces:** `struct VideoEdit { qint64 startMs = 0; qint64 endMs = 0; /* 0 = bis Ende */ QRect crop; /* in Videopixeln, leer = ganz */ };` `struct VideoExportResult { bool ok; QString path; QString error; };` `VideoExportResult exportVideo(const QString &input, const VideoEdit&, SaveMode mode /* aus EditSaver.h */, std::function<bool(double)> progress = {});` – ffmpeg (`-ss/-to` genau, Neukodierung `libx264`/`aac`, wenn `crop` leer und nur geschnitten wird `-c copy` ab Keyframe **nicht** verwenden: genaue Schnitte), Ablauf wie `EditSaver`: temporäre Datei im selben Ordner, Metadaten/Aufnahmedatum (`-map_metadata 0`, `creation_time`) übernehmen, Replace: atomar ersetzen + mtime/atime des Originals wiederherstellen, Copy: `<name>_edit.<ext>` (Kollision `_edit2`). Seitenverhältnis-Presets (frei/1:1/4:3/16:9/3:2) rechnet die Oberfläche in `crop` um. Fehler/Abbruch räumen die temporäre Datei auf und lassen das Original unberührt.

- [x] **Step 1: Tests** (lavfi-Testvideo 4 s, 320×240) – `trimGivesTheRequestedDuration` (±0,3 s per `ffprobe`), `cropGivesTheRequestedSize` (gerade Maße; ungerade werden auf gerade abgerundet), `copyNamingAndOriginalUntouched`, `replaceKeepsMtime`, `cancelLeavesNothingBehind`, `invalidRangeIsRejected` (Start ≥ Ende, Ende > Dauer wird auf Dauer begrenzt), `brokenInputFailsCleanly`, `readOnlyReplaceFails`.
- [x] **Step 2–4:** (Ergebnis hat zusätzlich `cancelled`; Encoder je Container: mp4/m4v/mov/3gp/mkv → H.264+AAC (mp4-artige mit `+faststart`), webm → VP9+Opus; Zeit-Parameter `-ss` vor `-i`, Dauer per `-t`; Zusatztests Ablehnen leerer/negativer Bereiche, mkv/webm) FAIL → implementieren (`QProcess`, Fortschritt aus `-progress pipe:1`) → PASS.
- [x] **Step 5:** Commit `Video: trim and crop export through ffmpeg`.

### Task 5: Video-Editor-Oberfläche

**Files:** Create `src/qml/VideoEditorPage.qml`; Modify `src/app/VideoController.*` (`exportVideo` asynchron mit Signal `exportFinished`), `ViewerPage.qml` (Aktion „Bearbeiten" für Videos, `Ctrl+E`), `Main.qml`; Test `tests/tst_videocontroller.cpp`

**Interfaces – Produces:** `VideoController::startExport(mediaId, startMs, endMs, QRectF cropFraction, bool replace)`, Signale `exportProgress(double)`, `exportFinished(bool ok, QString messageOrPath)`; nur lokale Videos (Cloud-Videos: Aktion deaktiviert, Hinweis „erst lokal speichern").

- [x] **Step 1: Tests** – `exportRunsInBackgroundAndScansTheResult` (Kopie wird nach dem Export im Index sichtbar), `cloudVideosAreRefused`.
- [x] **Step 2–4:** (Abweichungen: `VideoEdit.cropFraction` (Anteile des Bildes) ergänzt, damit die Oberfläche das Videoformat nicht kennen muss; der Index erfährt von der Kopie über das Signal `newFileCreated` → `GalleryController::rescan()` in `main.cpp`; ein zweiter Export während eines laufenden wird mit Meldung abgelehnt) FAIL → implementieren → PASS.
- [x] **Step 5:** UI: Vorschau mit Start-/Ende-Griffen auf einer Zeitleiste, Zuschneide-Rahmen (CropOverlay wiederverwenden), Presets, Speichern-Dialog wie beim Foto-Editor. Sichtprüfung per Screenshot, Interaktionen in `PROGRESS.md`.
- [x] **Step 6:** Commit `Video: editor page`.

### Task 6: Schema v6 – Gesichter, Personen, Protokoll, OCR

**Files:** Modify `src/core/Database.cpp`; Create `src/core/FaceRepository.{h,cpp}`, `src/core/AnalysisLog.{h,cpp}`; Test `tests/tst_faces.cpp`, `tests/tst_database.cpp`

**Interfaces – Produces:** Migration v6: `persons(id INTEGER PRIMARY KEY, name TEXT, thumbnail_face_id INTEGER, created_ms INTEGER NOT NULL, embedding BLOB, embedding_version TEXT)`, `faces(id INTEGER PRIMARY KEY, media_id INTEGER NOT NULL REFERENCES media(id) ON DELETE CASCADE, person_id INTEGER REFERENCES persons(id) ON DELETE SET NULL, x REAL, y REAL, w REAL, h REAL, confidence REAL, embedding BLOB, embedding_version TEXT)` (Koordinaten als Anteile 0…1), `analysis_state(media_id INTEGER PRIMARY KEY REFERENCES media(id) ON DELETE CASCADE, faces_ms INTEGER, classify_ms INTEGER, ocr_ms INTEGER, gps_ms INTEGER, mtime_ms INTEGER)`, `media_ocr(media_id INTEGER PRIMARY KEY REFERENCES media(id) ON DELETE CASCADE, text TEXT NOT NULL)`, `analysis_log(id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, message TEXT NOT NULL, media_id INTEGER)`, `ALTER TABLE online_folders` hat `ml_enabled` bereits. `FaceRepository`: `addFaces(mediaId, QList<FaceRecord>)`, `facesOf(mediaId)`, `persons()` (Name, Anzahl Bilder, Titelgesicht), `personsOf(mediaId)`, `mediaOfPerson(personId)`, `rename(personId, name)` → `RenameResult { Renamed, WouldMerge(otherId) }`, `merge(from, into)`, `removeOrphanPersons()`, `clearFacesOf(mediaId)`; `AnalysisLog::add(message, mediaId)`, `entries(limit)`, `prune(maxEntries = 5000)`.

- [x] **Step 1: Tests** – v5→v6 Migration; `facesCascadeWithMedia`; `renameToExistingNameAsksForMerge` (Groß/Klein egal, Name mit `;`/Emoji ok, leerer Name verboten); `mergeMovesAllFaces`; `orphanPersonsAreRemoved`; `personRepresentativeIsStable`; `logPrunes`; `analysisStateResetsWhenFileChanges` (neuer `mtime_ms` → Zustand ungültig).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Analysis: schema v6, faces/persons/log repositories`. (Abweichung: `personNamesOf(mediaId)` statt `personsOf`; zusätzlich `AnalysisState` in `src/core/AnalysisState.*` für die Schritt-Zustände.)

### Task 7: Schritt-Schnittstellen und echte Implementierungen

**Files:** Create `src/core/AnalysisSteps.h`, `src/core/ModelLocator.{h,cpp}`, `src/core/OpenCvSteps.{h,cpp}`, `src/core/TesseractOcr.{h,cpp}`, `scripts/fetch-models.sh`; Modify `CMakeLists.txt` (OpenCV, Tesseract, `OPTIONAL` falls Pakete fehlen → Schritte „nicht verfügbar"); Test `tests/tst_steps.cpp`

**Interfaces – Produces:** `struct DetectedFace { QRectF box; /* Anteile */ double confidence; };` `class FaceDetector { virtual QList<DetectedFace> detect(const QImage&) = 0; };` `class FaceEmbedder { virtual std::optional<QVector<float>> embed(const QImage &faceCrop) = 0; /* L2-normalisiert */ virtual QString version() const = 0; };` `class ImageClassifier { virtual QList<QPair<QString,double>> classify(const QImage&, int maxResults) = 0; };` `class OcrEngine { virtual QString recognize(const QImage&) = 0; };` `ModelLocator { QString dir(); std::optional<QString> path(ModelKind) ; QStringList missing(); }` – `ModelKind { YuNet, SFace, EfficientNetLite0, EfficientNetLite2 }`; `createFaceDetector/…` geben `nullptr` zurück, wenn Modell oder Bibliothek fehlt; `createOcrEngine(languages = "deu+eng")` prüft `tessdata`. ImageNet-Labels (`imagenet_labels.txt`, 1000 Zeilen, aus dem Handy-Repo `feature-facetag` bzw. dem Modell-Paket) liegen im Modellordner; Klassifikator ohne Labels ist „nicht verfügbar".

- [x] **Step 1: Tests** – `locatorFindsAndReportsMissingModels` (Temp-Ordner mit leeren Dateien), `factoriesReturnNullWithoutModels`, `preprocessingShapes` (Eingabe-Aufbereitung für YuNet/SFace/EfficientNet als reine Funktionen: Größe, Kanalreihenfolge, Normalisierung, an synthetischen Bildern), `l2NormalisationAndCosine` (Hilfsfunktionen), `realModelsRunIfPresent` (QSKIP ohne Modelle: YuNet auf einem Farbfeld → keine Gesichter, SFace-Embedding hat 128 Werte, Länge 1; EfficientNet liefert ≤ 5 Ergebnisse mit Konfidenz 0…1), `ocrOnRenderedText` (QSKIP ohne tessdata: gerenderter Text „Hallo Welt 123" wird erkannt).
- [x] **Step 2–4:** FAIL → implementieren → PASS. `scripts/fetch-models.sh` mit Quell-URLs, SHA-256-Prüfung, Lizenzhinweis; **nicht** ausführen, nur auf Anweisung des Nutzers.
- [x] **Step 5:** Commit `Analysis: step interfaces, OpenCV and Tesseract implementations`. (Abweichung: fetch-models.sh lädt EfficientNet-Lite nicht — im ONNX-Zoo nur Lite4; Datei muss vom Nutzer bereitgestellt werden; Klassifikator erwartet NCHW. `FaceMath`/`AnalysisSteps.cpp` ergänzt.)

### Task 8: Clustering und Personenpflege

**Files:** Create `src/core/FaceClustering.{h,cpp}`; Test `tests/tst_clustering.cpp`

**Interfaces – Consumes:** `FaceRepository`. **Produces:** `class FaceClustering { explicit FaceClustering(FaceRepository&, double threshold = 0.363); qint64 assign(qint64 faceId, const QVector<float> &embedding, const QString &version); /* nächste Person mit Cosine ≥ Schwelle, sonst neue Person; aktualisiert den Repräsentanten als Mittelwert der Mitglieder (normalisiert) */ void recluster(); /* alle Gesichter mit gleicher Version neu verteilen, Namen bleiben (größte Überlappung) */ };` Gesichter verschiedener Embedding-Versionen werden nie gemeinsam geclustert.

- [x] **Step 1: Tests** (synthetische Vektoren in 128 Dimensionen) – `similarFacesJoinOnePerson`, `dissimilarFacesMakeNewPeople`, `thresholdBoundary` (genau 0.363 gehört dazu, knapp darunter nicht), `representativeIsTheNormalisedMean`, `versionsNeverMix`, `namedPersonKeepsNameAfterRecluster`, `emptyAndZeroVectorsAreIgnored`, `orderDoesNotChangeTheClusterCountForWellSeparatedData`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Analysis: cosine clustering of faces`.

### Task 9: AnalysisPipeline

**Files:** Create `src/core/AnalysisPipeline.{h,cpp}`; Test `tests/tst_pipeline.cpp`

**Interfaces – Consumes:** Task 6–8, `CloudThumbnails::fullFile`, `MetadataReader`, `TagRepository::replaceAuto`. **Produces:** `struct AnalysisOptions { bool faces, tags, ocr, cloudGps; QString classifierModel; int maxTags = 5; double minTagConfidence = 0.1; };` `struct AnalysisConditions { std::function<bool()> onAcPower, unmetered; bool onlyOnAc, onlyUnmetered; };` `struct AnalysisSteps { FaceDetector *detector; FaceEmbedder *embedder; ImageClassifier *classifier; OcrEngine *ocr; };` `class AnalysisPipeline : QObject { AnalysisPipeline(AnalysisSteps, AnalysisOptions, AnalysisConditions, std::function<std::optional<QString>(const MediaRecord&)> localFileFor /* Cloud: Download */); struct Stats { int processed, skipped, failed; }; Stats runOnce(std::atomic_bool *cancel); /* alle Fotos ohne gültigen analysis_state, in Chargen, Cloud-Zeilen nur in Ordnern mit ML-Schalter */ Q_SIGNALS: void progress(int done, int total); };` Je Bild: laden (Orientierung anwenden), Gesichter → Embedding → Clustering, Klassifikation → `replaceAuto` (nur Konfidenz ≥ Mindestwert), OCR → `media_ocr`; Cloud-GPS aus dem Kopf der Datei lesen und in die Zeile schreiben; `analysis_state` je Schritt; Videos und nicht lesbare Formate werden übersprungen (protokolliert nur bei Fehlern); Bedingungen werden vor jedem Bild geprüft (Abbruch → `skipped`, kein Fehler).

- [x] **Step 1: Tests** (Fakes zählen Aufrufe) – `eachStepRunsOnceAndStateIsStored`, `secondRunSkipsUnchangedAndRerunsChangedFiles`, `oneBadImageDoesNotStopTheRun` (Fake wirft/liefert Fehler für Bild 2, Bild 3 wird trotzdem fertig, Log-Eintrag mit Bild-ID), `brokenAndHugeFilesAreLogged` (0-Byte-JPEG, Müll-Datei, 20000×20000-PNG-Header → Log statt Absturz), `stepsAreSkippedWhenOffOrMissing`, `autoTagsRespectMaxAndMinConfidenceAndKeepManual`, `cloudRowsOnlyInMlFolders`, `conditionsPauseTheRun` (nicht am Netzteil → `skipped`), `cancelStopsBetweenImages`, `vanishedFileIsLoggedNotRetriedForever` (zweiter Lauf versucht es erst nach Dateiänderung), `cloudGpsIsReadFromTheHeader`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Analysis: pipeline with per-image error handling`. (Zusätze: `MediaRepository::updateGps`, `OnlineFolderRepository::setMlEnabled/mlEnabledFolders`, `AnalysisState::setOcrText/ocrText`.)

### Task 10: Hintergrunddienst, Sperre, Headless-Modus

**Files:** Create `src/core/AnalysisLock.{h,cpp}`, `src/core/ServiceUnits.{h,cpp}`; Modify `src/main.cpp` (`--analyze` ohne GUI, Exit-Code), Test `tests/tst_analysislock.cpp`, `tests/tst_serviceunits.cpp`

**Interfaces – Produces:** `class AnalysisLock { static std::unique_ptr<AnalysisLock> tryAcquire(const QString &dataDir); }` (`flock` auf `analysis.lock` plus PID; veraltete Sperre eines toten Prozesses wird übernommen); `namespace ServiceUnits { struct Spec { QString exePath; int intervalMinutes; }; QString analyzeService(const Spec&); QString analyzeTimer(const Spec&); /* CPUQuota=100%, Nice=19, IOSchedulingClass=idle */ bool install(const QString &unitDir, const Spec&); bool remove(const QString &unitDir); struct Status { bool installed, enabled; QDateTime lastRun; QString lastResult; }; Status status(...); }` – `enable/disable` rufen `systemctl --user` über eine austauschbare `Runner`-Funktion auf (Tests prüfen nur die Argumente, starten kein systemd).

- [x] **Step 1: Tests** – `secondProcessCannotAcquire` (zwei Instanzen, zweite scheitert), `staleLockOfADeadProcessIsTaken` (Sperrdatei mit nicht existierender PID, ohne flock), `lockIsReleasedOnDestruction`, `unitsContainTheLimits`, `installWritesIntoTheGivenDirectoryOnly` (nie ins echte `~/.config`), `removeDeletesBoth`, `enableCallsSystemctlUserWithTheRightArguments`, `exeWithSpacesIsQuoted`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Analysis: lock file, systemd user units, headless mode`. (Zusätze: `PowerState`, `src/app/HeadlessAnalysis.*` mit Exit-Codes 0/1/2/75/78, Settings-Einträge ml*/analysis*/backgroundAnalysis. Headless analysiert keine Cloud-Bilder (kein Login ohne Fenster); `Status` hat `lastRunText` statt `lastRun`.)

### Task 11: Analyse-Oberfläche und „Jetzt schreiben"

**Files:** Create `src/app/AnalysisController.{h,cpp}`, `PersonsModel.*`, `LogModel.*`, `src/qml/PersonsPage.qml`, `LogPage.qml`, `AnalysisSettings.qml`; Modify `DetailsPanel.qml` (Abschnitte Gesichter, Texterkennung, Auto-Tags mit Konfidenz), `TagsPage.qml` (Mindest-Konfidenz gilt auch hier, schon da), `Main.qml`, `SettingsPage.qml`, `src/core/XmpTags.{h,cpp}` (`writeAuto`, `writeFaceNames`), `src/core/WriteQueue.*` (Auto-Schreibliste); Test `tests/tst_analysiscontroller.cpp`, `tests/tst_xmptags.cpp`

**Interfaces – Produces:** `AnalysisController`: Start/Stopp in der App, Fortschritt, Status der Modelle (`modelStatus`), Optionen je Schritt (Aus/Modell), Bedingungen, Dienst an/aus (`ServiceUnits`), `Q_INVOKABLE writeMetadataNow(bool tags, bool faces, bool ocr)` (mit Zählern; Tags als `galgal:Tags` mit `Confidence`, Namen als MWG-`RegionList` Typ `Face`; vorhandene fremde Regionen bleiben; Zeiten bleiben), Personen: `renamePerson` mit Rückfrage-Signal bei Zusammenführung. `XmpTags::writeAuto(path, QList<XmpGalgalTag> autos, appVersion)` ersetzt nur Einträge mit Konfidenz; `writeFaceNames(path, QList<FaceRegion>)` ersetzt nur eigene Regionen (Marker `galgal` im `mwg-rs:Extensions`/Name-Präfix nicht nötig: eigene Regionen sind die mit `Type=Face` und passender Fläche; fremde Regionen anderer Typen bleiben).

- [x] **Step 1: Tests** – `writeAutoKeepsManualAndForeignXmp`, `writeFaceNamesKeepsForeignRegions`, `writeNowCountsAndSkipsUnsupportedFormats`, `renameToExistingNameSignalsMerge`, `personsModelShowsUnknownNumbering` („Unbekannt #n"), `modelStatusListsMissingModels`, `serviceToggleUsesInstallAndEnable`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** QML: Personen-Raster (Kreise wie Alben), Klick → Galerie der Person (`MediaFilter.personId`), Umbenennen/Zusammenführen-Dialog mit Warnung, Protokoll-Seite (Klick öffnet das Bild), Einstellungen „Analyse" (je Schritt Aus/Modell, Netzteil/unbegrenzte Verbindung, Dienst, Status letzter Lauf), „Jetzt schreiben" mit Bestätigung und Ergebnis. Sichtprüfung per Screenshot, Interaktionen in `PROGRESS.md`. (Abweichungen: Protokoll-Klick öffnet kein Bild (kein Einzel-Viewer ohne Raster), OCR-Text wird nicht in Dateien geschrieben, Zusammenführen nur über Umbenennen, Sichtprüfung nur per Offscreen-Smoke-Test der Seiten ohne QML-Fehler; Tests liegen in tst_xmpwrite/tst_analysiscontroller.)
- [x] **Step 6:** Commit `Analysis: persons, log, settings, write metadata now`.

### Task 12: Volltextsuche

**Files:** Modify `src/core/Database.cpp` (Migration v7: `search_fts` + Trigger-freie Pflege durch `SearchIndex`), Create `src/core/SearchIndex.{h,cpp}`, `src/app/SearchController.*`, `src/qml/SearchPage.qml`; Test `tests/tst_search.cpp`

**Interfaces – Produces:** FTS5-Tabelle `search_fts(media_id UNINDEXED, name, tags, people, ocr, tokenize='unicode61 remove_diacritics 2')`; `class SearchIndex { void reindexMedia(qint64 id); /* Name, Tags (manuell + Auto ab Mindest-Konfidenz), Personen, OCR */ void reindexAll(); void remove(qint64); QList<qint64> search(const SearchQuery&) const; static QString escape(const QString &userInput); /* jedes Wort als Präfix-Term in Anführungszeichen, FTS-Syntax neutralisiert */ };` `struct SearchQuery { QString text; bool useTags = true, usePeople = true, useOcr = true, useName = true; std::optional<QDate> from, to; /* auf smart_ms */ SortMode sort; };` Index wird bei Tag-/Personen-/OCR-Änderungen und nach dem Scan gepflegt (Hooks in `TagRepository`, `FaceRepository`, Pipeline, Scanner-Löschung), Neuaufbau-Knopf in den Einstellungen.

- [x] **Step 1: Tests** – `findsByNameTagPersonOcr`, `umlautsAndAccentsMatchLoosely` („uber" findet „über", „cafe" findet „café"), `prefixSearchOnTheLastWord`, `ftsSyntaxIsNeutralised` (`"`, `*`, `OR`, `-x`, `(a`, `NEAR`, nur Operatoren → kein SQL-Fehler, sinnvolle Treffer), `emptyQueryReturnsNothingNotEverything`, `filtersSwitchFieldsOff` (Tags aus → Treffer nur über OCR), `dateRange`, `deleteRemovesFromIndex`, `autoTagsOnlyAboveMinConfidence`, `tenThousandRowsStayFast` (10 000 Zeilen, Suche < 100 ms), `reindexAllMatchesIncremental`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** `SearchPage.qml`: Eingabefeld (Eingabe-Verzögerung 250 ms), Schalter Tags/Personen/OCR/Name, Datumsbereich, Ergebnisraster als `GalleryPage` mit `MediaFilter.mediaIds`/Reihenfolge, Auswahl und Sortierung. Sichtprüfung per Screenshot. (Abweichung: Suche als `searchMode` der GalleryPage mit `MediaFilter.fts/smartFrom/smartTo` statt `mediaIds`; Datumsfelder als Text yyyy-mm-dd; Index-Pflege per Hooks in TagController/AnalysisController/Pipeline + `SearchController::sync` nach Scans; keine Screenshot-Prüfung, nur Offscreen-Smoke.)
- [x] **Step 6:** Commit `Search: full text index and search page`.

### Task 13: Karte

**Files:** Create `src/core/MapClustering.{h,cpp}`, `src/core/GpsWriter.{h,cpp}`, `src/app/MapController.*`, `src/qml/MapPage.qml`; Modify `src/core/MediaRepository.*` (`MediaFilter.bounds`), `GalleryPage.qml` (Aktion „Ort setzen" bei Auswahl), `CMakeLists.txt`; Test `tests/tst_mapclustering.cpp`, `tests/tst_gps.cpp`

**Interfaces – Produces:** `struct GeoPoint { double lat, lon; qint64 mediaId; };` `QList<MapCluster> clusterPoints(const QList<GeoPoint>&, double zoom, double cellPixels = 80);` (Web-Mercator-Projektion in Bildschirmpixel, Raster-/Distanzclustering, Cluster mit Anzahl, Schwerpunkt, Titelbild = jüngstes; Punkte mit gleichen Koordinaten bleiben zusammen bis Zoomgrenze, dann gestapelt); ungültige Koordinaten (NaN, |lat| > 90, |lon| > 180, exakt 0/0) werden ignoriert. `GpsWriter::set(path, lat, lon)` schreibt `Exif.GPSInfo.*` (Ref + Rational) per exiv2 atomar wie `XmpTags::writeManual` (Kopie + `rename`, Zeiten erhalten), nur JPEG/TIFF/WebP/PNG-mit-EXIF-fähigen Formaten (`supportsWriting`); `MapController`: `Q_INVOKABLE QVariantList clustersFor(QRectF viewBounds, double zoom)`, `setLocation(QList<qint64> ids, double lat, double lon)` (DB sofort, Dateien über die Schreibwarteschlange-Mechanik). Karte: `QtLocation` `Map` mit OSM-Plugin, runde Thumbnail-Marker, Klick auf Cluster → Galerie der Bilder, Zoomgrenzen, Ansicht bleibt beim Zurückkehren erhalten.

- [x] **Step 1: Tests** – `nearbyPointsMergeAtLowZoomAndSplitAtHighZoom`, `antimeridianIsHandled` (Punkte bei ±179,9°), `polesAndInvalidPointsAreIgnoredOrClamped`, `clusterHasCentroidCountAndNewestCover`, `identicalCoordinatesStayTogether`, `performanceFiftyThousandPoints` (< 200 ms), `gpsWriterRoundTrip` (Setzen → `MetadataReader` liest dieselben Werte; Süd/West-Vorzeichen), `gpsWriterKeepsOtherExifAndMtime`, `unsupportedFormatIsReported`, `setLocationUpdatesTheRowAtOnce`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** `MapPage.qml` wie beschrieben; Sichtprüfung per Screenshot (OSM-Kacheln brauchen Netz: ohne Netz Platzhalterhinweis, kein Absturz), Interaktionen in `PROGRESS.md`. (Abweichungen: Paket qt6-location-plugins fehlt auf dem Rechner (setup-toolchain.sh ergänzt, Nutzer muss es ausführen) → Karte zeigt Platzhalter, nur Offscreen-Smoke ohne Kacheln; `GeoPoint.whenMs`, `MapCluster.mediaIds/bbox`, `MapController.clustersFor(south,west,north,east,zoom)` mit 4 Zahlen; Cluster-Klick zoomt, bei hohem Zoom Galerie des Ausschnitts (`MediaFilter.bounds`); „Ort setzen“ per Koordinaten-Eingabe; Schreiben per QtConcurrent statt WriteQueue; `ImageMetaEdit` aus XmpTags extrahiert.)
- [x] **Step 6:** Commit `Map: clustering, markers and setting locations`.

### Task 14: Abschluss Meilenstein 4

- [ ] **Step 1:** Voll-Build im Hintergrund mit `-j1`, danach `ctest --test-dir build --output-on-failure` → alle grün, keine Warnungen aus eigenem Code.
- [ ] **Step 2:** Neue Strings extrahieren (C++ als C++, QML als JavaScript; unter zsh die Schlüsselwörter als Array übergeben), `po/de/galgal-linux.po` ergänzen, `msgfmt -c` ohne Fehler.
- [ ] **Step 3:** Messungen in `PROGRESS.md`: Pipeline-Durchsatz mit Fake-Schritten (2500 Bilder), echte Modelle nur, wenn der Nutzer `scripts/fetch-models.sh` ausgeführt hat; Suche (10 000/100 000 Zeilen), Kartenclustering (50 000 Punkte), Video-Export (Testvideo).
- [ ] **Step 4:** `PROGRESS.md` aktualisieren, Commit `M4 done: progress notes and German translation`. Danach frischen Reviewer über M4 schicken (Review Focus oben), Befunde beheben, Plan für Meilenstein 5 schreiben.

---

## Folgemeilensteine

Siehe Tabelle am Ende von `2026-10-24-m1-gallery-viewer.md` (M5–M7 unverändert; M2 und M3 erledigt).
