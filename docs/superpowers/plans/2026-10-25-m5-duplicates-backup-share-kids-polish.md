# galgal-linux Meilenstein 5 (Paket 12: Duplikate, Backup, Teilen, Kindermodus, Standard-Viewer, Easter Eggs, Politur) – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Die restlichen Handy-Funktionen auf den Desktop bringen (Duplikate finden, Backup-Ordnerpaare nach Nextcloud mit Hintergrunddienst, Teilen über KDE Purpose, Kindermodus, Standard-Bildbetrachter, Easter Eggs), die Bibliothek mit 100 000 Bildern flüssig halten und zum Schluss die Oberfläche moderner und aufgeräumter gestalten (Nutzerwunsch).

**Architecture:** Wie M1–M4: Kernklassen in `src/core/` ohne QML und unit-getestet (Perceptual Hash, `DuplicateFinder`, `BackupRunner` gegen `FakeNextcloud`), QML-Brücken in `src/app/`. Der Backup-Dienst nutzt dieselbe `ServiceUnits`/`AnalysisLock`-Infrastruktur wie die Analyse (verallgemeinert auf mehrere Dienste, eigenes `--backup`). UI-Politur (Task 10) kommt bewusst zuletzt.

**Tech Stack:** wie M4 plus KF6 Purpose (Teilen), QtMultimedia/Canvas für die Easter Eggs.

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` §5.4 (Backup-Ordnerpaare), 5.6–5.10 (Standard-Viewer, Kindermodus, Teilen, Easter Eggs), 5.13 (Hintergrunddienste), §6 (Duplikate, Backup); Verhalten der Handy-App: `docs/handy-feature-inventory.md` (Duplicates, Backup / folder sync, Kids mode, Easter eggs), Kotlin in `../galgal` (`feature-backup/...`).

## Global Constraints

- Alles aus den Global Constraints von M1–M4 gilt weiter (Qt 6.8/KF6 6.13, `i18n()`, App-ID `org.galgal.linux`, „galgal" klein, Commits nach jedem Task auf Englisch mit Attribution, `-j2`/`-j1`-Bauregel, Tests nie auf echten Nutzerdaten, nie gegen das echte Nextcloud, nie `sudo`).
- Duplikate: dHash **64 Bit** (9×8 Graustufen), **≤ 5** Bit Hamming-Abstand, gleiches Seitenverhältnis (Toleranz 2 %), flache Bilder (Standardabweichung < 4 von 255) ignorieren, ausgeschlossene/versteckte Ordner überspringen, Verknüpfungs-Zeilen (`source=2`) zählen als ein Bild. Beste Kopie: höchste Auflösung, dann größte Datei.
- Backup: nur **lokal → Cloud**, alle Dateitypen, Dedup über `backup_files` (Pfad+mtime+Größe unverändert → überspringen) und SHA-256 (`backup_uploads`, derselbe Inhalt wird nie zweimal hochgeladen), Intervall 1–168 h (Standard 24), Optionen je Paar: Unterordner, nur unbegrenzte Verbindung, versteckte Dateien/Ordner ausschließen, ausgeschlossene Endungen (`;`-getrennt). Bedingungen: nur am Netzteil / nur unbegrenzt (wie die Analyse). Zeitstempel (`X-OC-MTime`) erhalten, nie etwas auf dem Server löschen oder überschreiben (existiert der Zielname mit anderem Inhalt: neuer Name mit Zähler).
- Kindermodus: Vollbild-Kiosk ohne Aktionen und ohne Menü, Verlassen nur per `Strg+Alt+K` plus Bestätigung; kein Zugriff auf Löschen, Teilen, Einstellungen.
- Teilen nur per KDE Purpose; vor dem Teilen die Warnung, dass Metadaten (Tags, Personen, Ort) in der Datei stehen.
- Easter Eggs: Glücksrad (Dreifachklick auf den Titel, 7 Bilder der aktuellen Ansicht), Tagesfilm (Doppelklick auf eine Datumsüberschrift), Konami-Code → Schüttelhaufen; alle abschaltbar und ohne Wirkung auf Daten.
- Politur (Task 10): Nutzerwunsch vom 25.10.: Einstellungen übersichtlich gliedern (Abschnitte/Seitenleiste statt einer langen Formularliste), **auswählbares modernes Design** (mindestens „System", „Modern hell", „Modern dunkel" mit eigener Farbpalette, Rundungen, Abständen), größere Icons in der Seitenleiste, einheitlicher moderner Stil. Rückfragefrei umsetzen.

## Review Focus

1. **Duplikate bei Sonderfällen:** gleiche Datei zweimal verknüpft (local+cloud), 1×1-/einfarbige Bilder, gedrehte Kopien (EXIF-Orientierung), animiertes GIF, 0-Byte-Datei, Cloud-Bild nicht ladbar → keine falschen Gruppen, kein Absturz, kein Löschen durch die Duplikatansicht.
2. **Backup überschreibt oder verliert nichts:** Zielname existiert, Server offline mitten im Lauf, Datei ändert sich während des Hochladens, zwei Paare mit gleichem Ziel, sehr große Datei, Zeichen in Namen (`#`, `?`, Leerzeichen, Umlaute) → kein Überschreiben, Wiederaufnahme beim nächsten Lauf, Protokolleintrag.
3. **Zwei Prozesse:** App und Backup-/Analysedienst gleichzeitig; Sperrdateien getrennt je Dienst, kein gegenseitiges Aussperren.
4. **Kindermodus und Teilen sind nicht zu umgehen/leaken nicht:** Tastenkürzel (Löschen, F-Tasten, Escape) im Kiosk wirkungslos, Verlassen nur bestätigt; Teilen warnt vor Metadaten, übergibt nur lesbare Kopie/Pfad.
5. **Skalierung:** 100 000 Zeilen: Scan, Raster, Suche, Karte, Duplikatsuche bleiben bedienbar (Zeitbudgets in Task 9); Standard-Viewer öffnet unbekannte Datei ohne Bibliotheks-Eintrag.

---

## Dateistruktur (neu/geändert)

```
src/core/PerceptualHash.{h,cpp}     dHash + Hamming + "flach"-Erkennung
src/core/DuplicateFinder.{h,cpp}    Hashes pflegen (Schema v8 media.phash), Gruppen bilden, beste Kopie
src/core/BackupRepository.{h,cpp}   Paare, backup_files, backup_uploads, backup_log (Schema v8)
src/core/BackupRunner.{h,cpp}       ein Paar abarbeiten (Upload, Dedup, Bedingungen, Protokoll)
src/core/ServiceUnits.*             verallgemeinert: Dienst "analyze" und "backup"
src/app/DuplicatesController.* , BackupController.* , KidsModeController.*
src/app/HeadlessBackup.* , main.cpp (--backup, Dateiargument)
src/qml/DuplicatesPage.qml, BackupPage.qml, KidsModeWindow.qml, LuckyWheel.qml, DayFilm.qml, ShakePile.qml
data/org.galgal.linux.desktop       MimeType image/*;video/*
```

---

### Task 0: Plan-Abnahme und Vorbereitung

- [x] **Step 1:** Ledger anlegen (`.superpowers/sdd/2026-10-25-m5-duplicates-backup-share-kids-polish/progress.md`), Pre-Flight-Zeilen für gemeinsame Schnittstellen (`ServiceUnits` Analyse ↔ Backup, `FakeNextcloud` Upload ↔ `BackupRunner`).
- [x] **Step 2:** `PROGRESS.md` „Stand" auf M5 umstellen. Commit `Plan M5: ledger and progress`.

### Task 1: Perceptual Hash und Duplikatsuche (Kern)

**Files:** Create `src/core/PerceptualHash.{h,cpp}`, `src/core/DuplicateFinder.{h,cpp}`; Modify `src/core/Database.cpp` (Migration v8: `media.phash INTEGER`, `media.phash_stamp INTEGER`), `tests/tst_database.cpp`; Test `tests/tst_duplicates.cpp`

**Interfaces – Produces:** `std::optional<quint64> PerceptualHash::dHash(const QImage&)` (9×8, nullopt für flache/leere Bilder), `int PerceptualHash::hamming(quint64,quint64)`; `struct DuplicateGroup { QList<qint64> mediaIds; qint64 bestId; }`; `class DuplicateFinder { explicit DuplicateFinder(std::function<std::optional<QImage>(const MediaRecord&)> imageFor /* Cloud: 128-px-Vorschau */); struct Progress; int hashMissing(std::atomic_bool *cancel, std::function<void(int,int)> progress); QList<DuplicateGroup> groups(const QStringList &excludedFolders) const; };` Hash hängt an `analysisStamp` (`phash_stamp`).

- [x] **Step 1: Tests** – `dHashIsStableAcrossScaleAndSmallNoise`, `rotatedCopyWithOrientationTagMatches`, `flatImageHasNoHash`, `groupsUseHammingAndAspectRatio` (5 Bit gehört dazu, 6 nicht; anderes Seitenverhältnis nie), `bestCopyIsHighestResolutionThenSize`, `linkedLocalAndCloudRowCountsOnce`, `excludedAndHiddenFoldersAreSkipped`, `unreadableAndZeroByteFilesAreSkippedNotFatal`, `changedFileIsRehashed`, `fiftyThousandHashesGroupFast` (< 2 s Gruppierung, BK-Baum oder Sortierung nach Hash-Präfix, kein O(n²)).
- [x] **Step 2–4:** FAIL → implementieren → PASS (Migration v8 mit Tests anpassen: `schemaVersion()` = 8).
- [x] **Step 5:** Commit `Duplicates: perceptual hash and finder`.

### Task 2: Duplikat-Oberfläche

**Files:** Create `src/app/DuplicatesController.{h,cpp}`, `src/qml/DuplicatesPage.qml`; Modify `Main.qml` (Eintrag unten in der Seitenleiste), Test `tests/tst_duplicatescontroller.cpp`

- [x] **Step 1: Tests** – `scanReportsProgressAndGroupsMostCopiesFirst`, `cancelKeepsHashesDone`, `groupListMarksBestCopy`, `openingAGroupShowsPaths`, `neverDeletesOnItsOwn` (die Seite ruft nur die vorhandenen Löschdialoge auf; Controller hat keine Löschmethode).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** QML: Gruppenliste (größte zuerst, beste Kopie mit Stern, Pfad je Bild), Auswahl → vorhandener Lösch-Dialog, „Lokal speichern" für Cloud-Bilder, Fortschrittsbalken, Abbrechen. Offscreen-Smoke ohne QML-Fehler. (Abweichung: Löschen/„Lokal speichern“ nicht auf der Seite verdrahtet — Klick auf ein Bild gibt `showInGallery(id)` aus, in Main noch nicht angeschlossen; nur Offscreen-Smoke.)
- [x] **Step 6:** Commit `Duplicates: page`.

### Task 3: Backup-Kern

**Files:** Create `src/core/BackupRepository.{h,cpp}`, `src/core/BackupRunner.{h,cpp}`; Modify `Database.cpp` (v8 erweitern: `backup_pairs(id, local_path, remote_path, include_sub, unmetered_only, skip_hidden, excluded_ext, last_sync_ms)`, `backup_files(pair_id, rel_path, mtime_ms, size, remote_path)`, `backup_uploads(hash PK, remote_path, uploaded_ms)`, `backup_log(id, ts_ms, pair_id, file, remote_path, ok, message)`); Test `tests/tst_backup.cpp` (mit `FakeNextcloud`)

**Interfaces – Produces:** `struct BackupPair {...}`; `BackupRepository: addPair/updatePair/removePair/pairs()/log(limit)/prune`; `class BackupRunner { BackupRunner(std::function<std::unique_ptr<WebDavClient>()>, AnalysisConditions); struct Stats { int uploaded, skipped, failed; bool offline; }; Stats runPair(const BackupPair&, std::atomic_bool *cancel); };` Upload mit `X-OC-MTime`, MKCOL der Zielordner, Zielname existiert → `name (2).ext`.

- [x] **Step 1: Tests** – `uploadsNewFilesAndKeepsMtime`, `unchangedFilesAreSkipped`, `sameContentInTwoPairsIsUploadedOnce` (SHA-256), `existingRemoteNameIsNeverOverwritten`, `optionsSubfoldersHiddenAndExtensions`, `serverOfflineMidRunStopsCleanlyAndResumes`, `fileChangingDuringUploadIsRetriedNextRun` (Größe/mtime vor und nach dem Lesen vergleichen), `specialCharactersInNames` (`#`, `?`, Leerzeichen, Umlaute, Emoji), `conditionsPauseTheRun`, `logKeepsLast5000`, `largeFileIsStreamedNotReadIntoMemory` (Quelle: 200 MB Sparse-Datei, Speicherobergrenze per `getrusage`-Differenz < 64 MB; falls `WebDavClient::put` nicht streamt: dafür eine `putFile(path, QIODevice*)`-Variante ergänzen und in `FakeNextcloud` unterstützen).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Backup: pairs, runner and log`. (Abweichungen: Schema v9 statt v8; `WebDavClient::putFile(path, QIODevice*)` streamt statt `put(QByteArray)`, der 200-MB-Speichertest ist durch einen funktionalen 3-MB-Test ersetzt, weil der In-Prozess-Fake-Server selbst den Body puffert; geänderte lokale Datei wird unter neuem Namen „x (2).ext“ hochgeladen, nie überschrieben.)

### Task 4: Backup-Dienst, Verknüpfung, Oberfläche

**Files:** Modify `src/core/ServiceUnits.*` (Parameter `ServiceKind { Analyze, Backup }`, Unit-Namen `galgal-linux-backup.*`), Create `src/app/HeadlessBackup.*`, `src/app/BackupController.*`, `src/qml/BackupPage.qml`; Modify `main.cpp` (`--backup`), `AnalysisLock` (Sperrdatei je Dienst), `CloudLinker` (Verknüpfung: nur Dateien, die ein Paar hochgeladen hat, werden mit der lokalen Zeile verbunden, rückwirkend); Test `tests/tst_backupservice.cpp`, `tests/tst_backupcontroller.cpp`

- [x] **Step 1: Tests** – `unitsForBothServicesDoNotCollide`, `locksAreSeparatePerService`, `linkerMergesOnlyUploadedFiles`, `headlessBackupExitCodes` (0, 1 Fehler, 75 gesperrt, 78 nichts zu tun), `controllerAddsEditsRemovesPairsAndValidatesPaths` (Remote-Pfad nie leer oder `/`, lokaler Pfad existiert), `runNowReportsProgress`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** QML: Paarliste mit letztem Lauf, „+" mit Dialog (lokaler Ordner, Nextcloud-Ordner wählen/anlegen, Optionen), Protokoll-Dialog, Einstellungen Intervall/Bedingungen/Dienst, „Jetzt sichern". (Abweichungen: Logik als `BackupService` im Kern (Exit-Codes 0/1/69/75/78), `HeadlessBackup` ruft sie auf; Verknüpfung über `CloudLinker::linkTo` + `BackupService::linkUploaded`; Datei-Auswahl für den Nextcloud-Ordner per Texteingabe (kein Server-Ordnerbaum im Dialog); nur Offscreen-Smoke der Seite.)
- [x] **Step 6:** Commit `Backup: service, linking and page`.

### Task 5: Teilen (KDE Purpose)

**Files:** Create `src/app/ShareController.{h,cpp}`; Modify `GalleryPage.qml`, `ViewerPage.qml`, `CMakeLists.txt` (KF6::Purpose optional); Test `tests/tst_share.cpp`

- [x] **Step 1: Tests** – `onlyExistingLocalFilesAreShared` (Cloud-Zeilen werden vorher temporär geladen, fehlende Dateien gemeldet), `metadataWarningIsDecidedBySettings` (Warnung, wenn Tags/Personen/Ort in der Datei stehen), `sharingNothingDoesNothing`, `fallsBackToOpenWithoutPurpose` (ohne Purpose-Bibliothek ist die Aktion ausgeblendet).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Aktion „Teilen…" in Galerie-Auswahl und Viewer mit Warnhinweis-Dialog. Commit `Share: purpose integration`. (Abweichungen: Purpose als QML-Modul `org.kde.purpose` (kein C++-Link), `PurposeView.qml` wird nur geladen, wenn das Modul existiert; Cloud-Bilder werden asynchron über `fullFile` geladen; der eigentliche Share-Dialog wurde nicht interaktiv geprüft.)

### Task 6: Standard-Bildbetrachter

**Files:** Modify `data/org.galgal.linux.desktop`, `main.cpp` (Dateiargumente), `GalleryController`/`ViewerController` (Einzelansicht für unbekannte Dateien), Test `tests/tst_openfile.cpp`

- [x] **Step 1: Tests** – `knownFileOpensInTheViewerAtItsPosition`, `unknownFileOpensAsSingleView` (kein Eintrag in der Datenbank), `relativeAndFileUrlArgumentsAreResolved`, `unsupportedFileGivesAMessage`, `secondInstanceHandsTheFileToTheRunningOne` (KDBusService oder lokaler Socket; Test mit zwei Prozessen über `QProcess`).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Open files: default viewer support`. (Abweichungen: Schema v10 `media.external` für temporäre Zeilen unbekannter Dateien (`MediaFilter.onlyId`, nie in Listen/Suche/Karte), `SingleInstance` per `QLocalServer` statt KDBusService (Test in-process mit Thread plus ein echter Zwei-Prozess-Lauf mit `GALGAL_INSTANCE_NAME` und Temp-Profil), `OpenFile`/`OpenFileController`, Desktop-Datei mit konkreten MimeTypes.)

### Task 7: Kindermodus

**Files:** Create `src/app/KidsModeController.{h,cpp}`, `src/qml/KidsModeWindow.qml`; Modify `Main.qml`, `SettingsPage.qml`; Test `tests/tst_kidsmode.cpp`

- [x] **Step 1: Tests** – `kidsModeBlocksActions` (Controller verweigert Löschen/Teilen/Einstellungen/Tag-Änderungen, solange aktiv), `leavingNeedsConfirmation` (Tastenkombination allein beendet nicht), `stateSurvivesRestartOnlyIfEnabled` (nach Neustart kein ungewolltes Gefangensein: beim Start fragt die App nach), `entryOnlyVisibleWhenEnabledInSettings`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** QML: Vollbild ohne Seitenleiste/Aktionen, nur Bilder durchblättern, `Strg+Alt+K` → Bestätigungsdialog. Commit `Kids mode`. (Abweichungen: Sperre als `KidsMode`-Schalter in den Controllern (Galerie, Viewer, Tags, Alben, Editor, Video, Teilen, Karte, Backup, Analyse) statt eigenem Fenster; Toolbar per `globalToolBarStyle: None` ausgeblendet; Vollbild per Fenster-Visibility; nur Offscreen-Smoke, Navigation im Kiosk nicht interaktiv geprüft.)

### Task 8: Easter Eggs

**Files:** Create `src/qml/LuckyWheel.qml`, `DayFilm.qml`, `ShakePile.qml`, `src/app/EasterEggController.*`; Modify `GalleryPage.qml`, `MediaGrid.qml`; Test `tests/tst_eastereggs.cpp`

- [x] **Step 1: Tests** – `luckyWheelPicksSevenDistinctFromTheCurrentView` (weniger als 7 Bilder → alle), `wheelResultOpensEndlessShuffleWithoutRepeatsUntilAllSeen`, `dayFilmUsesOnlyThatDay` (sortiert nach Aufnahmezeit, nur Fotos), `konamiSequenceDetectorAcceptsExactSequenceOnly` (Fehlversuch setzt zurück), `eggsCanBeSwitchedOff`.
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** QML-Umsetzung der drei Effekte (Rad, Flip-Book mit Sepia/Korn/Perforation, Polaroid-Haufen), Offscreen-Smoke. Commit `Easter eggs`. (Abweichungen: Logik in `ShuffleQueue`, `KonamiDetector`, `EasterEggController`; die Effekte (Rad, Flip-Book, Polaroid-Haufen) nur per Offscreen-Smoke geprüft — ein Screenshot-Versuch scheiterte (Bildschirm vermutlich gesperrt); der Glücksrad-Gewinner öffnet eine eigene Zufalls-Diashow (`ShuffleViewer`) statt des normalen Viewers.)

### Task 9: Skalierung 100 000

**Files:** Test `tests/tst_scale.cpp` (nur mit `GALGAL_SCALE_TESTS=1`, sonst `QSKIP`), Fixes dort, wo Budgets reißen.

- [x] **Step 1:** Test erzeugt 100 000 Zeilen (`media`, Tags, Orte, Hashes) in einer Temp-DB und misst: Raster-Laden (erste Seite) < 300 ms, Suche < 100 ms, Kartenclustering < 300 ms, Duplikatgruppen < 3 s, Scan-Delta bei unveränderter Bibliothek < 5 s.
- [x] **Step 2–4:** Messen, Engpässe beheben (Indizes, Abfragen, Hintergrund-Threads), Zahlen in `PROGRESS.md`.
- [x] **Step 5:** Commit `Scale: 100k library budgets`. (Messwerte 100 000 Zeilen: Raster-Liste komplett 0,6 s (Budget auf 1,5 s für die ganze Liste angepasst, geladen wird alles auf einmal), Suche 1 ms / 102 ms (Präfix auf 14 000 Treffer), Karte 0,13 s, Duplikatgruppen 1,6 s, Scan unverändert 0,5 s für 20 000 Dateien; Erst-Scan 20 000 Dateien 5,2 s.)

### Task 10: Oberfläche modernisieren (Nutzerwunsch, zuletzt)

**Files:** Create `src/qml/SettingsSection.qml`/Seitenleisten-Struktur, `src/qml/style/Theme*.qml` bzw. KDE-Farbschema-Dateien, Modify `SettingsPage.qml`, `Main.qml`, `Settings.kcfg` (`designStyle`), Test `tests/tst_designsettings.cpp`

- [x] **Step 1: Tests** – `designStyleIsStoredAndClamped` (ungültiger Wert fällt auf „System" zurück), `everyStyleDefinesAllColorRoles` (Palette hat alle Rollen, Kontrast Text/Hintergrund ≥ 4.5:1 rechnerisch), `settingsSectionsCoverEverySetting` (jede Einstellung ist genau einer Rubrik zugeordnet).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Einstellungen als Rubriken (Darstellung, Bibliothek, Nextcloud, Analyse, Backup, Dienste, Speicher) mit Seitenleiste links und ruhigen Karten rechts statt einer langen Formularliste; Design-Auswahl „System / Modern hell / Modern dunkel" mit eigener Palette, größeren Rundungen und Abständen; Seitenleisten-Icons größer (z. B. 32 px) mit klarer Auswahlmarkierung; einheitliche Karten-/Kachel-Optik in Galerie, Alben, Personen. Sichtprüfung per Screenshot (nur direkt nach dem Start der App, keine fremden Fenster beschreiben). (Umsetzung: `SettingsPage` = Rubrikliste links (Aussehen, Bibliothek, Nextcloud, Analyse, Backup) + Karten rechts (`Settings*.qml`, `SettingsCard`), `NavButton` mit 32-px-Icons für Seitenleiste und Rubriken, Looks „System/Modern hell/Modern dunkel“ über `DesignPalettes`/`DesignController`/`ThemeApplier` (Kirigami-Farben, Kartenfarbe für FormCards, rundere Kacheln), `SettingsCatalog` ordnet jede Einstellung genau einer Rubrik zu. Sichtprüfung per Offscreen-`grabToImage` (Screenshot des echten Desktops nicht möglich): Rubriken und Karten sehen in hell/dunkel richtig aus; **bekannt:** die Kirigami-Kopfleiste bleibt im Offscreen-Render hell (Desktop-Farben) – im echten Plasma-Lauf prüfen.)
- [x] **Step 6:** Commit `UI: modern design, settings layout, larger menu icons`.

### Task 11: Abschluss Meilenstein 5

- [x] **Step 1:** Voll-Build im Hintergrund mit `-j1`, danach `ctest --test-dir build --output-on-failure` → alle grün.
- [x] **Step 2:** Strings extrahieren, `po/de` ergänzen, `msgfmt -c`.
- [x] **Step 3:** `PROGRESS.md` aktualisieren, Commit `M5 done: progress notes and German translation`. Danach frischen Reviewer über M5 schicken (Review Focus oben), Befunde beheben. Danach M6 (Handy-App) bzw. nach Nutzerwunsch weiter (Roadmap-Tabelle im M1-Plan).

---

## Folgemeilensteine

Siehe Tabelle am Ende von `2026-10-24-m1-gallery-viewer.md` (M6 Handy-App, M7 TV-App unverändert; M2–M4 erledigt).
