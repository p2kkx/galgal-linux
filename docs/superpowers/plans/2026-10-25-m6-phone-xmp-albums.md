# M6 – Handy-App: XMP-Tags, Alben-Dateien, Original↔Backup Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (Nutzerwahl: Native, alle Tasks selbst, TDD, nach jedem Task committen). Steps use checkbox (`- [ ]`) syntax.

**Goal:** Die Android-App `~/projects/galgal` liest/schreibt Tags und Personennamen als XMP im selben Format wie galgal-linux, synchronisiert ihre Alben mit den `*.galgal.json`-Dateien in Nextcloud und gleicht Handy-Original und Backup-Kopie ab.

**Architecture:** Neues reines Kotlin-Modul `core-format` (XMP-Merge mit Adobe `xmpcore`, Alben-Dateiformat 4.2 inkl. Merge/Matching) ohne Android-Typen, damit es per JUnit testbar ist. Die Android-Seite hängt es an: Schreibwarteschlange (WorkManager) für manuelle Tags/Namen, `XmpIndexer` nach dem MediaStore-Sync, `CollectionSync` (Portierung von `CollectionSync.cpp`), Reconcile Original↔Cloud-Kopie. Room Version 20 bringt alle neuen Spalten/Tabellen.

**Tech Stack:** Kotlin 2.0, Room 2.6.1, WorkManager 2.9.1, Hilt, OkHttp (vorhanden), `com.adobe.xmp:xmpcore:6.1.11` (Maven Central, rein Java), JUnit 4.

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` §4.1, 4.1a, 4.1b, 4.2, 4.3. Referenzimplementierung (Verhalten, Testwerte): `~/projects/galgal-linux/src/core/{XmpTags,CollectionFile,CollectionMerge,CollectionSync}.cpp` und `tests/tst_collection*.cpp`, `tests/tst_xmp*.cpp`.

**Repo/Branch:** Arbeit im Repo `~/projects/galgal` auf dem Branch **`feature/m6-xmp-tags-albums`** (nicht auf `master`, nicht pushen). Dieser Plan liegt im galgal-linux-Repo. Commit-Nachrichten Englisch, kurz; Commit-Footer laut Sitzungs-Hinweis. Kommentare im Handy-Code Englisch, Texte in `strings.xml` EN + `values-de`.

## Global Constraints

- Bauen/Prüfen nur mit `~/.claude/skills/android-dev` (Skill vorher laden): `export JAVA_HOME=~/android-toolchain/jdk17 ANDROID_HOME=~/android-toolchain/android-sdk`, `GRADLE=~/android-toolchain/gradle/bin/gradle` (nicht `./gradlew`), `--console=plain` in Datei umleiten, kein `clean`, kein `connectedAndroidTest`. Standard-Verifikation: `$GRADLE :app:assembleDebug :app:testDebugUnitTest`.
- Kein JitPack. `feature-*`-Module hängen nicht voneinander ab; Gemeinsames in `core-*`.
- Room: jede `Flow<List>`-Query mit `@Transaction`; Massenschreiben gebatcht; bekannte Bildzeilen nur per `UPDATE`, nie `REPLACE` (FK-Cascade löscht sonst Tags/Gesichter). `image_fts.tagNames` nach Tag-Änderungen per `TagDao.rebuildFtsTagNames` neu aufbauen.
- Metadaten-Schreiben erhält die Datei-mtime (MediaStore `DATE_MODIFIED` zurücksetzen wie `MetadataWriteUseCase.restoreLastModified`).
- XMP: Namespace `https://galgal.app/xmp/1.0/` (`galgal:Tags` = Bag von Structs `Label`, `Confidence` (fehlt = MANUAL), `AppVersion`); `dc:subject` nur MANUAL-Tags; ML-Tags nie nach `dc:subject`; Personennamen als MWG-Regionen (`mwg-rs:Regions`, `Type=Face`, `Name`, Area normiert, **Mittelpunkt**-Koordinaten); `lr:hierarchicalSubject` nicht schreiben. Immer lesen-ändern-schreiben, fremdes XMP bleibt unangetastet. Schreiben nur JPEG, PNG, WebP; HEIC/Video bleiben DB-only.
- Datei ist Wahrheit für MANUAL-Tags (Re-Index ersetzt die manuellen Tags des Bildes durch `dc:subject` ∪ galgal-Einträge ohne Confidence); AUTO-Tags entfernt der Re-Index nie. Ein nicht lesbares XMP ist **nicht** „keine Tags“.
- Alben-Datei: `galgal-collections/<bereinigter Name>.galgal.json`, `"format":"galgal-collection","version":1`; `items[].path` relativ zur Album-Datei (`/`, URL-unkodiert, `null` bei localOnly); Zeitstempel ISO 8601 UTC mit Millisekunden und `Z`; `removed[].path` relativ wie `items[].path`, bei localOnly-Tombstones zusätzlich `name`/`size`/`device`; Grabstein `{"id","deleted":true,"deletedAt"}`; Tombstones 90 Tage; Schreiben mit `If-Match`, bei 412 neu laden + mergen (höchstens 5 Runden); Umbenennen = neue Datei (gleiche `id`) + alte löschen; Upload-Ziel für lokale Bilder `galgal-uploads/<Album>/` mit `X-OC-MTime`.
- Kindermodus: jeder neue Hintergrundschreiber (Schreibwarteschlange, Album-Sync, Reconcile) prüft `KidsMode.active` selbst – UI-Sperren allein schützen nicht.
- Abweichung vom bisherigen Handy-Verhalten (Spec §4.1/4.3, Nutzerentscheidung): manuelle Tags und Personennamen werden sofort (Warteschlange) in die Datei geschrieben, abschaltbar (Einstellung, Default **an**). ML-Tags, Gesichter-Boxen und OCR gehen weiter nur über den „Jetzt schreiben“-Knopf mit den bestehenden Schaltern (Default aus).

## Review Focus

1. Datei mit fremdem XMP (Lightroom-Bewertung, digiKam-`dc:subject`, andere Namespaces) → nach jedem Schreiben bleibt alles Fremde erhalten, nur `dc:subject`/`galgal:*`/MWG-Namen ändern sich (Task 2, 3).
2. Kaputtes/abgeschnittenes XMP, Datei ohne XMP, HEIC/Video, schreibgeschützte Datei → kein Absturz, nichts gelöscht, kein „leere Tag-Liste“-Überschreiben, Fehler landet in der Warteschlange mit Wiederholung (Task 2, 4, 5).
3. Von galgal-linux geschriebene Album-Datei mit nicht verfügbaren Einträgen, `localOnly` eines anderen Geräts, Tombstones und unbekannten Feldern → Round-Trip über das Handy ändert diese Einträge nicht (Task 6, 9).
4. Gleichzeitige Änderung zweier Geräte, 412, Album auf dem anderen Gerät gelöscht/umbenannt, offline gewesenes Handy → Merge nach Spec, Album wird nicht wiederbelebt (Task 6, 9).
5. Kindermodus aktiv, Nextcloud nicht verbunden, Cloud-Kopie nicht erreichbar (Offline/401) → kein Schreiben, keine verlorenen Änderungen (alles bleibt „dirty“ für den nächsten Lauf) (Task 4, 9, 11).

---

### Task 0: Branch, Modul `core-format`, Abhängigkeit

**Files:**
- Create: `core-format/build.gradle.kts`, `core-format/src/main/AndroidManifest.xml` (Muster: `core-model`), `core-format/src/test/kotlin/com/galgal/format/SmokeTest.kt`
- Modify: `settings.gradle.kts`, `gradle/libs.versions.toml` (`xmpcore`, `json-jvm` für Tests), `app/build.gradle.kts` und später die nutzenden Module (`implementation(project(":core-format"))`)

**Interfaces:**
- Produces: Gradle-Modul `:core-format`, Paket `com.galgal.format` (Unterpakete `xmp`, `collection`).

- [ ] **Step 1:** Skill `android-dev` laden; `git branch --show-current` muss `feature/m6-xmp-tags-albums` zeigen.
- [ ] **Step 2:** Modul als Android-Library nach dem Muster von `core-model` anlegen (ohne Compose), `testImplementation(libs.junit)` und `testImplementation("org.json:json:20240303")` über den Katalog, `implementation(libs.xmpcore)` (`com.adobe.xmp:xmpcore:6.1.11`).
- [ ] **Step 3:** `SmokeTest` mit `XMPMetaFactory.create()` + Namespace-Registrierung `https://galgal.app/xmp/1.0/`/`galgal`; `$GRADLE :core-format:testDebugUnitTest` → PASS (lädt die neue Abhängigkeit aus Maven Central).
- [ ] **Step 4:** Commit `Add core-format module`.

### Task 1: XMP-Lesen (`XmpDoc.parse/read`) mit Linux-Fixtures

**Files:**
- Create: `core-format/src/main/kotlin/com/galgal/format/xmp/XmpModels.kt`, `.../xmp/XmpDoc.kt`
- Test: `core-format/src/test/kotlin/com/galgal/format/xmp/XmpReadTest.kt`, Fixtures `core-format/src/test/resources/xmp/*.xmp`

**Interfaces:**
- Produces (alle in `com.galgal.format.xmp`):
  - `data class XmpGalgalTag(val label: String, val confidence: Double?, val appVersion: String)` (`confidence == null` = MANUAL)
  - `data class FaceRegion(val name: String, val cx: Double, val cy: Double, val w: Double, val h: Double)` (MWG: Mittelpunkt + Größe, Bruchteile des aufrechten Bildes)
  - `data class XmpTagData(val subjects: List<String>, val galgalTags: List<XmpGalgalTag>, val faces: List<FaceRegion>, val ok: Boolean)`
  - `class XmpDoc private constructor(...)` mit `companion fun parse(xml: String?): XmpDoc` (null/leer → leeres Dokument mit `ok=true`; nicht parsebar → `ok=false`), `fun read(): XmpTagData`, `val ok: Boolean`
  - `fun XmpTagData.manualTags(): List<String>` = `dc:subject` ∪ galgal-Einträge ohne Confidence, case-insensitiv dedupliziert, Reihenfolge des ersten Auftretens.

- [ ] **Step 1:** Fixtures mit dem CLI `exiv2` aus einem winzigen JPEG erzeugen (`exiv2 -pX file.jpg > fixture.xmp`): (a) von galgal-linux geschrieben: dazu `galgal-linux`s `XmpTags::writeManual/writeAuto/writeFaceNames` über ein kleines Testprogramm oder per `exiv2 -M"set Xmp.dc.subject XmpBag Strand" …` nachbauen und mit `exiv2 -pX` prüfen, dass `Xmp.galgal.Tags[1]/galgal:Label` etc. erscheinen; (b) Paket im alten Handy-Format (Struktur siehe `MetadataWriteUseCase.buildXmpPacket`, `rdf:parseType="Resource"`); (c) digiKam/Lightroom-artig mit `xmp:Rating`, `lr:hierarchicalSubject`, `dc:subject`; (d) kaputtes XML; (e) MWG-Regionen mit Name `Anna`, `Type=Face`, `stArea:x/y/w/h`.
- [ ] **Step 2:** Tests `readsLinuxWrittenTags`, `readsOldPhoneFormat`, `manualTagsUnionDeduplicatesCaseInsensitive` (`["Strand","strand"]` + galgal-Label `Meer` ohne Confidence → `["Strand","Meer"]`), `autoTagsStayOutOfManual` (Eintrag mit `Confidence=0.8` nicht in `manualTags`), `readsFaceRegionsWithNames`, `brokenXmlIsNotOkAndNotEmpty` (`ok=false`), `nullPacketIsEmptyButOk`. FAIL sehen.
- [ ] **Step 3:** Implementieren; xmpcore-Pfade: `dc:subject` über `getArrayItem`, `galgal:Tags[i]/galgal:Label` über Strukturpfade, MWG über `mwg-rs:Regions/mwg-rs:RegionList[i]/mwg-rs:Name` und `…/mwg-rs:Area/stArea:cx`-Felder (`stArea:x`, `stArea:y`, `stArea:w`, `stArea:h`; Namespace `http://ns.adobe.com/xmp/sType/Area#`, `mwg-rs` = `http://www.metadataworkinggroup.com/schemas/regions/`). Alle Namespaces einmalig registrieren.
- [ ] **Step 4:** Tests PASS; Commit `XMP: read tags and face regions (compatible with galgal-linux)`.

### Task 2: XMP-Merge-Schreiben

**Files:**
- Modify: `.../xmp/XmpDoc.kt`
- Test: `.../xmp/XmpWriteTest.kt`

**Interfaces:**
- Consumes: Task 1.
- Produces: auf `XmpDoc` (jeweils neues `XmpDoc`, Original unverändert):
  - `fun withManualTags(manual: List<String>, appVersion: String, keepAuto: Set<String>? = null): XmpDoc` – ersetzt `dc:subject` durch `manual` (leer → Property entfernen) und die galgal-Einträge ohne Confidence durch `manual`; AUTO-Einträge bleiben (oder nur die mit Label in `keepAuto`).
  - `fun withAutoTags(autos: List<XmpGalgalTag>, appVersion: String): XmpDoc` – ersetzt genau die Einträge mit Confidence; Einträge ohne Confidence in `autos` werden ignoriert.
  - `fun withFaceNames(faces: List<FaceRegion>): XmpDoc` – entfernt nie vorhandene Regionen; liegt der Mittelpunkt innerhalb von 5 % des Bildes einer vorhandenen Face-Region, wird diese umbenannt, sonst angehängt; setzt `mwg-rs:AppliedToDimensions` nicht (unbekannt).
  - `fun withGalgalExtras(faces: List<GalgalFace>, ocrText: String?, appVersion: String): XmpDoc` mit `data class GalgalFace(val personName: String?, val confidence: Double, val x: Double, val y: Double, val w: Double, val h: Double)` – schreibt wie bisher `galgal:Faces`/`galgal:OcrText`/`galgal:AppVersion` (nur „Jetzt schreiben“).
  - `fun serialize(): String` – gültiges `xpacket`-Paket mit 2 KB Padding.

- [ ] **Step 1:** Tests: `foreignXmpSurvivesEveryWriter` (Fixture (c): `xmp:Rating` und `lr:hierarchicalSubject` nach allen vier `with…` unverändert), `manualTagsReplaceSubjectAndKeepAuto`, `removingAllManualTagsRemovesSubject`, `keepAutoDropsRemovedAutoLabels`, `autoTagsNeverEnterDcSubject`, `faceNameRenamesRegionWithinFivePercent`, `faceNameAppendsNewRegion`, `existingRegionsAreNeverRemoved`, `roundTripThroughSerializeAndParse`, `linuxFixtureRoundTripKeepsAllLinuxFields`. FAIL sehen.
- [ ] **Step 2:** Implementieren (xmpcore `XMPMeta` ändern, `XMPMetaFactory.serializeToString` mit `SerializeOptions().setPadding(2048)`). Neue Datei ohne XMP: leeres Dokument erzeugen.
- [ ] **Step 3:** Tests PASS; Commit `XMP: read-modify-write merge for tags, faces and extras`.
- [ ] **Step 4 (Interop-Gegenprobe):** Ein serialisiertes Ergebnis per `exiv2 -pX` auf einer Test-JPEG prüfen (`Xmp.dc.subject`, `Xmp.galgal.Tags[1]/galgal:Label`, `Xmp.mwg-rs.Regions/…`); Befund in der Commit-Nachricht oder als Test-Kommentar festhalten.

### Task 3: XMP-Datei-Zugriff auf dem Handy (lesen/schreiben, Formate, mtime)

**Files:**
- Create: `core-mediastore/src/main/kotlin/com/galgal/mediastore/XmpFileAccess.kt`
- Create: `core-format/src/main/kotlin/com/galgal/format/xmp/XmpExtract.kt` + Test `XmpExtractTest.kt`
- Modify: `feature-settings/.../MetadataWriteUseCase.kt` (nutzt später `XmpFileAccess`, Task 4), `gradle` Abhängigkeiten

**Interfaces:**
- Consumes: Tasks 1–2.
- Produces:
  - `fun XmpExtract.fromBytes(head: ByteArray): String?` (rein, `core-format`): sucht `<x:xmpmeta` … `</x:xmpmeta>` (inkl. `<?xpacket end`), UTF-8, in JPEG/WebP/TIFF/PNG-iTXt (unkomprimiert); `null` wenn keins gefunden. Dient dem Lesen aus dem Range-GET der Cloud-Kopie.
  - `class XmpFileAccess @Inject constructor(context: Context)`:
    - `fun supportsWriting(mimeType: String?): Boolean` (nur `image/jpeg`, `image/png`, `image/webp`)
    - `fun read(mediaStoreUri: String): XmpDoc` (`ExifInterface.getAttribute(TAG_XMP)`, bei Fehler `XmpDoc.parse` mit `ok=false` – nie leeres Dokument bei Lesefehler)
    - `fun write(mediaStoreUri: String, transform: (XmpDoc) -> XmpDoc): XmpWriteResult` mit `enum class XmpWriteResult { OK, UNSUPPORTED, READ_ONLY, FAILED, UNREADABLE }`; liest, wendet `transform` an, schreibt über `openFileDescriptor("rw")` + `ExifInterface.saveAttributes()`, stellt `DATE_MODIFIED` wieder her (Muster `restoreLastModified`); bei `ok=false` im Original **nicht** schreiben (`UNREADABLE`).

- [ ] **Step 1:** `XmpExtractTest`: `findsPacketInJpegApp1Bytes`, `findsPacketAfterLargeExifPrefix` (Paket erst nach 200 KB, Kopf-Puffer 256 KB reicht), `returnsNullWithoutXmp`, `ignoresTruncatedPacket`. FAIL → implementieren → PASS.
- [ ] **Step 2:** `XmpFileAccess` implementieren (Android, nicht unit-getestet; Kompilieren prüfen `$GRADLE :core-mediastore:compileDebugKotlin`). Gerätetest ist nicht möglich: im Commit-Text „nicht auf Gerät geprüft“ vermerken.
- [ ] **Step 3:** Commit `XMP: byte extractor and file access with mtime preserved`.

### Task 4: Schema v20 (Teil 1: Tags/XMP), Schreibwarteschlange, `MetadataWriteUseCase` umbauen

**Files:**
- Modify: `core-database/.../entity/ImageEntity.kt` (neue Spalten `xmpStamp: Long?`, `cloudEtag: String?`), `.../Migrations.kt` (`MIGRATION_19_20`), `.../GalgalDatabase.kt` (Version 20), `.../DatabaseModule.kt` (Migration registrieren)
- Create: `core-database/.../entity/XmpWriteQueueEntity.kt`, `.../dao/XmpWriteQueueDao.kt`, `feature-settings/.../XmpWriteWorker.kt`, `.../XmpWriteScheduler.kt`
- Modify: `feature-settings/.../MetadataWriteUseCase.kt`, `core-preferences/.../AppPreferencesRepository.kt` (`xmpWriteImmediately`, Default true), Tag-/Namens-Schreibstellen (`TagDao`-Nutzer in `core-cache`/`feature-facetag`: dort `XmpWriteScheduler.enqueue(imageIds)` nach manuellen Tag-/Namensänderungen)
- Test: `core-format/src/test/.../xmp/ManualTagsSyncPlanTest.kt` (reine Planlogik, siehe unten)

**Interfaces:**
- Consumes: `XmpFileAccess`, `XmpDoc`.
- Produces:
  - Tabelle `xmp_write_queue(imageId INTEGER PK, generation INTEGER, attempts INTEGER, lastError TEXT?, queuedAt INTEGER)`; `XmpWriteQueueDao`: `upsertBump(ids)`, `due(limit)`, `deleteIfGeneration(imageId, generation)`, `markFailed(imageId, error)`.
  - `XmpWriteScheduler.enqueue(imageIds: List<Long>)`: schreibt Zeilen mit erhöhter `generation` und startet Unique-Work `xmp_write` (KEEP, Backoff exponentiell); Worker prüft `KidsMode.active` und `xmpWriteImmediately`, sonst `Result.retry()` bzw. beendet ohne zu löschen.
  - Reine Funktion (`core-format`): `fun planManualWrite(dbManual: List<String>, fileManual: List<String>): Boolean` – nur schreiben, wenn die case-insensitiv verglichenen Mengen verschieden sind (vermeidet unnötige Dateiänderungen).
  - `MetadataWriteUseCase.writeAll()` benutzt `XmpFileAccess.write` + `withManualTags`/`withAutoTags`/`withFaceNames`/`withGalgalExtras` statt `buildXmpPacket` (Packet-Ersetzung entfällt); Schalter und Ergebnisklasse bleiben.

- [ ] **Step 1:** Test `ManualTagsSyncPlanTest` (`equalSetsDifferentCaseNeedNoWrite`, `addedTagNeedsWrite`, `removedTagNeedsWrite`). FAIL → implementieren → PASS.
- [ ] **Step 2:** Migration 19→20 (nur die hier nötigen Spalten/Tabelle; Albumteil kommt in Task 7 als **gleiche** Version 20: Version erst einmal auf 20 setzen und in Task 7 `MIGRATION_19_20` erweitern, solange nichts ausgeliefert ist). `$GRADLE :core-database:kspDebugKotlin` exportiert `20.json`; Schema-Datei mitcommitten.
- [ ] **Step 3:** Queue-DAO, Worker, Scheduler; Einhängen nach manuellen Tag-Änderungen und Namens-Änderungen von Clustern (alle Bilder des Clusters mit `hasLocalCopy`). Nach Erfolg zusätzlich die Backup-Stempelzeile des Bildes in `folder_sync_files` löschen, damit der nächste Backup-Lauf die geänderte Datei neu hochlädt (Größe ändert sich meist, mtime bleibt).
- [ ] **Step 4:** `MetadataWriteUseCase` umbauen, Einstellung `xmpWriteImmediately` samt Schalter in den Einstellungen (Strings EN+DE `settings_xmp_write_immediately_*`). `$GRADLE :app:assembleDebug :app:testDebugUnitTest` → BUILD SUCCESSFUL.
- [ ] **Step 5:** Commit `Tags: write manual tags and names to XMP immediately via queue; metadata write as merge`.

### Task 5: Tags beim Indexieren lesen (`XmpIndexer`)

**Files:**
- Create: `core-format/src/main/kotlin/com/galgal/format/xmp/TagReconcile.kt` + Test `TagReconcileTest.kt`; `core-cache/.../XmpIndexer.kt` (oder neben `MediaStoreSyncManager`), Listener-Registrierung per `MediaSyncListenerModule.kt`
- Modify: `core-database/.../dao/ImageDao.kt` (`findForXmpRead(stampMismatch)`, `setXmpStamp(id, stamp)`), `TagDao`/`FaceInstanceDao`/`FaceClusterDao` falls Methoden fehlen

**Interfaces:**
- Consumes: `XmpFileAccess.read`, `XmpTagData.manualTags()`, `FaceRegion`.
- Produces (rein, `core-format`):
  - `data class TagDelta(val add: List<String>, val remove: List<String>)`
  - `fun TagReconcile.manualDelta(dbManual: List<String>, fileManual: List<String>): TagDelta` – case-insensitiv; Name der Datei gewinnt bei Schreibweise.
  - `data class DetectedFace(val id: Long, val clusterId: Long?, val clusterName: String?, val cx: Double, val cy: Double, val w: Double, val h: Double)`
  - `fun TagReconcile.nameFaces(regions: List<FaceRegion>, faces: List<DetectedFace>): List<NameAction>` mit `sealed interface NameAction { data class Name(clusterId: Long, name: String); data class Conflict(clusterId: Long, local: String, file: String) }` – IoU ≥ 0,5 zwischen Region und eigener Gesichts-Box (beide Mittelpunkt-Koordinaten, Bruchteile); Cluster ohne Namen bekommt den Namen, abweichender Name → `Conflict` (lokal gewinnt, Eintrag ins Protokoll).
- Android: `XmpIndexer.run()` nach jedem MediaStore-Sync (Listener) und nach Reconcile: für lokale, nicht verschobene Fotos mit `xmpStamp != dateModifiedSeconds*31 + fileSizeBytes` das XMP lesen; bei `ok=false` den Stempel **nicht** setzen und die Tags nicht anfassen; sonst DB-MANUAL-Tags (CrossRef mit `confidence IS NULL`) per `manualDelta` angleichen (Cross-Refs einfügen/löschen, fehlende Tags mit `source=MANUAL` anlegen, danach `rebuildFtsTagNames`), Namen anwenden, Stempel setzen. Gebatcht (z. B. 200 Bilder je Transaktion), im Hintergrund, bricht bei `KidsMode.active` nicht ab (nur Lesen), aber schreibt nur DB.

- [ ] **Step 1:** `TagReconcileTest`: `fileAddsAndRemovesManualTags`, `caseOnlyDifferenceIsNoChange`, `emptyFileRemovesAllManualButNotAuto` (Delta nur über die übergebenen Manual-Listen), `regionNamesUnnamedCluster`, `differentNameIsConflictAndLocalWins`, `iouBelowHalfDoesNotMatch`, `twoRegionsOneFaceNamesOnce`. FAIL → implementieren → PASS.
- [ ] **Step 2:** Face-Box-Konvention der Handy-App in `feature-facetag` (`FaceInstanceEntity.boundingBoxX/Y/Width/Height`) prüfen (Ecke vs. Mitte, Pixel vs. normiert, Orientierung) und in einem Kommentar am Konverter festhalten; Konverter `FaceInstanceEntity → DetectedFace` bzw. `GalgalFace → FaceRegion` mit Test (`topLeftBoxBecomesCentre`).
- [ ] **Step 3:** `XmpIndexer` und DAO-Methoden implementieren, Listener registrieren; `$GRADLE :app:assembleDebug :app:testDebugUnitTest`.
- [ ] **Step 4:** Commit `Index: read manual tags and face names from XMP`.

### Task 6: Alben-Dateiformat 4.2 (Kotlin-Portierung)

**Files:**
- Create: `core-format/src/main/kotlin/com/galgal/format/collection/{Collection.kt,CollectionJson.kt,CollectionPaths.kt,CollectionMatch.kt,CollectionMerge.kt}`
- Test: `core-format/src/test/kotlin/com/galgal/format/collection/{CollectionJsonTest,CollectionPathsTest,CollectionMatchTest,CollectionMergeTest}.kt`, Fixture `src/test/resources/collection/linux-written.galgal.json` (von galgal-linux erzeugt: mit Item ohne Pfad, localOnly eines anderen Geräts, Tombstones, unbekanntem Zusatzfeld, Grabstein-Datei zweite Fixture)

**Interfaces:**
- Produces (Paket `com.galgal.format.collection`, 1:1 zu `CollectionFile.h`/`CollectionMerge.h`):
  - `data class CollectionItem(path: String, name: String, size: Long, takenAt: String, addedAt: String, localOnlyDevice: String)` (`""` = null) mit `fun key(): String` (`path` sonst `local:<device>:<name>|<size>`)
  - `data class CollectionRemoved(path, name, device, size, removedAt)` mit `key()`
  - `data class Collection(id, name, createdAt, modifiedAt, modifiedBy, items, removed, deleted: Boolean, deletedAt: String, extra: JSONObject? )` – `extra` hält unbekannte Top-Level-Felder (Round-Trip)
  - `object CollectionJson { fun toJson(c: Collection): String; fun fromJson(json: String): Result<Collection> }` – andere `format`/neuere `version`/fehlende `id`/kaputtes JSON → `Result.failure` mit Meldung.
  - `object CollectionPaths { fun fileName(albumName: String): String; fun relativePath(collectionsDir: String, remoteFile: String): String; fun resolvePath(collectionsDir: String, relative: String): String }`
  - `interface MediaIndexView { fun byRemotePath(p: String): List<MediaCandidate>; fun byNameSize(name: String, size: Long): List<MediaCandidate> }`, `data class MediaCandidate(id: Long, name: String, takenAt: String, remotePath: String, size: Long, source: Int)` (0 lokal, 1 nur Cloud, 2 beides)
  - `enum class MatchKind { ByPath, ByLink, ByNameSize, ByNameSizeDate, Ambiguous, None }`, `data class Match(kind: MatchKind, mediaId: Long)`, `fun CollectionMatch.match(item, collectionsDir, index, thisDevice): Match`, `fun CollectionMatch.healedPath(item, m, collectionsDir, index): String`
  - `data class MergeContext(now: Instant, localChangedSinceLastSync: Boolean)`, `object CollectionMerge { const val TOMBSTONE_DAYS = 90; fun merge(local: Collection, remote: Collection, ctx: MergeContext): Collection; fun newestIndex(sameId: List<Collection>): Int }`

- [ ] **Step 1:** Zu jeder der vier Testklassen die Fälle aus den entsprechenden C++-Tests (`tests/tst_collectionfile.cpp`, `tst_collectionmerge.cpp`, …) mit denselben Werten übernehmen, plus: `linuxWrittenFileRoundTripsUnchanged` (`toJson(fromJson(x))` ist bis auf Einrückung gleich, unbekannte Felder und Tombstones bleiben), `timestampsHaveMillisAndZ`, `fileNameSanitisesAndLimits120CodePoints`, `relativePathExamples` (`relativePath("/galgal-collections","/Fotos/a.jpg") == "../Fotos/a.jpg"`), `graveWinsOverOlderAlbum`, `ownChangesAfterGraveRevive`, `removedAfterAddedWins`, `tombstoneOlderThan90DaysDropped`, `mergeOrderIndependent`. FAIL sehen.
- [ ] **Step 2:** Implementieren (`org.json`, `java.time.Instant`; Verhalten Zeile für Zeile an den C++-Dateien prüfen).
- [ ] **Step 3:** Tests PASS; Commit `Collections: file format, paths, matching and merge (port of galgal-linux)`.

### Task 7: Schema v20 (Teil 2: Alben), Repository

**Files:**
- Modify: `core-database/.../entity/AlbumEntity.kt` (neue Spalten `uuid`, `modifiedAt`, `dirty`, `remoteFile`, `remoteEtag`, `deletedAt`, `lastSyncAt`), `album_images` (neue Spalten `name`, `size`, `takenAt`, `remotePathAtAdd`), `.../Migrations.kt` (`MIGRATION_19_20` erweitern: UUIDs für bestehende Alben per Kotlin-Schleife mit `UUID.randomUUID()`, `dirty=1`, `modifiedAt=createdAt`; Item-Metadaten aus `images` befüllen), `.../dao/AlbumDao.kt`
- Create: `core-database/.../entity/AlbumForeignItemEntity.kt` (`album_foreign_items(albumId, key, json)` für nicht zuordenbare Einträge), `AlbumTombstoneEntity.kt` (`album_tombstones(albumId, key, path, name, size, device, removedAt)`), `core-database/.../dao/AlbumSyncDao.kt`
- Test: Migration wird durch Kompilieren + exportiertes Schema abgesichert; reine Logik in Task 8/9 getestet.

**Interfaces:**
- Produces: Version 20 vollständig (`20.json` neu exportieren, Task 4 hat die Version angehoben); `AlbumSyncDao`: `dirtyAlbums()`, `albumByUuid(uuid)`, `markClean(id, etag, remoteFile, syncedAt)`, `setRemote(id, etag, remoteFile)`, `foreignItems(albumId)`, `replaceForeignItems(albumId, items)`, `tombstones(albumId)`, `addTombstone(...)`, `replaceTombstones(albumId, list)`, `markDirty(albumId, modifiedAt)`.
- Bestehende Album-Änderungen (hinzufügen, entfernen, umbenennen, löschen, Löschen mit Dateien) rufen `markDirty` und schreiben bei Entfernen/Löschen Tombstones bzw. `deletedAt` (Album bleibt als Grabstein-Zeile bis zum Sync) – Einhängen in `AlbumPickerViewModel`/`AlbumsViewModel`/`AlbumDao`-Nutzern.

- [ ] **Step 1:** Entities/DAOs/Migration schreiben; `$GRADLE :core-database:kspDebugKotlin :app:assembleDebug`; Schema `20.json` committen.
- [ ] **Step 2:** Mutationen markieren (`markDirty`, Tombstones); alle Album-Queries, die gelöschte Alben (`deletedAt IS NOT NULL`) sonst anzeigen würden, filtern (`observeAlbums` etc., mit `@Transaction`).
- [ ] **Step 3:** Commit `Albums: schema v20 with uuid, sync state, tombstones and foreign items`.

### Task 8: WebDAV-Erweiterungen (ETag, Bedingungen, MOVE, Text-GET/PUT)

**Files:**
- Modify: `core-webdav/.../WebDavClient.kt`, `WebDavEntry`
- Test: `core-webdav/src/test/.../WebDavClientTest.kt` mit `MockWebServer` (`testImplementation("com.squareup.okhttp3:mockwebserver:<OkHttp-Version aus dem Katalog>")`)

**Interfaces:**
- Produces (`WebDavClient`, `account: NextcloudAccount` wie bei den vorhandenen Methoden):
  - `WebDavEntry` bekommt `etag: String` (Anführungszeichen entfernt, `OC-ETag` bevorzugt); `listFolder` fragt `getetag` mit.
  - `suspend fun stat(account, remotePath): DavStat?` (`data class DavStat(etag: String, size: Long, lastModified: Long)`; Depth 0; 404 → `null`)
  - `suspend fun getText(account, remotePath): DavText` (`data class DavText(status: Int, body: String, etag: String)`)
  - `suspend fun putText(account, remotePath, body: String, ifMatch: String? = null, ifNoneMatchStar: Boolean = false): DavPut` (`data class DavPut(status: Int, etag: String)`; 412 wird zurückgegeben, nicht geworfen; `Content-Type: application/json`)
  - `suspend fun move(account, fromPath, toPath, overwrite: Boolean = false): Int`
  - `suspend fun downloadHeadWithEtag(account, remotePath, maxBytes: Int): DavHead` (`data class DavHead(status, bytes: ByteArray, etag)`) für das XMP-Lesen.

- [ ] **Step 1:** MockWebServer-Tests: `listFolderReadsEtags`, `putWithIfMatchSendsHeaderAndReturns412`, `putIfNoneMatchStar`, `statUsesDepthZeroAndNullOn404`, `moveSendsDestinationHeader` (Destination = absolute URL, URL-kodiert), `getTextReturnsEtag`, `headRequestSendsRange`. FAIL → implementieren → PASS.
- [ ] **Step 2:** Commit `WebDAV: etags, conditional PUT, MOVE, depth-0 stat, text helpers`.

### Task 9: `CollectionSync` (Pull, Merge, Push)

**Files:**
- Create: `feature-nextcloud/.../collections/CollectionSyncUseCase.kt`, `.../CollectionStore.kt` (DB↔`Collection`), `.../CollectionSyncWorker.kt`, `.../CollectionSyncScheduler.kt`; Pure Teil: `core-format/.../collection/SyncPlan.kt`
- Modify: `core-preferences/.../AppPreferencesRepository.kt` (`collectionsFolder` Default `galgal-collections`, `uploadsFolder` Default `galgal-uploads`, `deviceName` Default `galgal-phone@<Build.MODEL>` einmalig erzeugt), `app/.../GalgalApplication.kt` (Scheduler)
- Test: `core-format/src/test/.../collection/SyncPlanTest.kt`, `feature-nextcloud/src/test/.../CollectionStoreTest.kt` (nur reine Mapping-Funktionen)

**Interfaces:**
- Consumes: Tasks 6–8; `ImageDao.findByRemotePath`, `findByDisplayNameAndSize`.
- Produces:
  - `CollectionSyncUseCase.syncAll(account): SyncResult` mit `data class SyncResult(pulled, pushed, merged, deleted, conflicts412: Int, offline: Boolean, unauthorized: Boolean, error: String?)`: listet `collectionsFolder` (Depth 1, ETags), lädt geänderte `*.galgal.json` (unveränderte ETag + nicht dirty werden übersprungen), `CollectionJson.fromJson`, bei zwei Dateien gleicher `id` gewinnt `newestIndex`; `CollectionMerge.merge`; wendet das Ergebnis auf die DB an (Einträge per `CollectionMatch.match` zuordnen, nicht zuordenbare als `album_foreign_items` bewahren, `healedPath` beim nächsten Schreiben übernehmen); schreibt dirty Alben mit `If-Match` (neu: `If-None-Match: *`), 412 → neu laden + mergen (max. 5 Runden); Umbenennen = neue Datei (Name über `CollectionPaths.fileName`, bei Kollision mit fremder Datei Suffix ` (2)`) + `DELETE` der alten; gelöschtes Album = Grabstein-Datei; Netzwerkfehler lassen alle Alben `dirty`; 401 setzt `unauthorized`.
  - Eigenes Item → `CollectionItem`: `hasCloudCopy && nextcloudRemotePath != null` → `path = relativePath(collectionsDir, remotePath)`; sonst `localOnlyDevice = deviceName` (`path` leer); `name`/`size`/`takenAt` (EXIF-Ortszeit `yyyy-MM-dd'T'HH:mm:ss` aus `exifDigitizedAt`, Format wie in `CollectionSync::toCollection` von galgal-linux), `addedAt` aus `album_images.addedAt`.
  - Reine Funktion `SyncPlan.decide(local: AlbumState?, remote: RemoteState?): Action` (`Pull`, `Push`, `Merge`, `Skip`, `DeleteLocal`, `WriteGrave`) mit den Regeln der Spec (Grabstein vs. eigene Änderungen nach `deletedAt`).
  - `CollectionSyncWorker`: eindeutiger periodischer Lauf (15 min, Netzwerk nötig) + einmaliger Lauf nach Albumänderungen (mit 5 s Verzögerung); beendet sofort mit Erfolg ohne Konto, ohne `unauthorized` zu wiederholen.
  - Kindermodus: Worker schreibt nicht, solange `KidsMode.active`; liest nie lokale Alben kaputt.

- [ ] **Step 1:** `SyncPlanTest` (`unchangedEtagAndCleanSkips`, `dirtyLocalPushes`, `remoteNewerPulls`, `graveWithoutLocalChangesDeletesLocal`, `graveWithLocalChangesAfterDeletedAtRevives`, `newRemoteAlbumCreatesLocal`, `twoFilesSameIdNewestWins`) und `CollectionStoreTest` (Mapping `AlbumEntity+Items → Collection`: lokales Bild → `localOnly`, Cloud-Bild → relativer `path`, Foreign-Items und Tombstones erscheinen unverändert in der ausgehenden Collection, `takenAt` im EXIF-Format). FAIL → implementieren → PASS.
- [ ] **Step 2:** Use Case, Store, Worker, Scheduler und Preferences; ETag-/Mismatch-Verhalten gegen `MockWebServer` testen (`CollectionSyncUseCaseTest` mit einem kleinen Fake-WebDAV-Server aus `MockWebServer`-Dispatcher: neues Album pushen, 412 → Merge → Push, fremde Datei mit `localOnly` anderen Geräts bleibt im Round-Trip identisch).
- [ ] **Step 3:** `$GRADLE :app:assembleDebug :app:testDebugUnitTest` → BUILD SUCCESSFUL; Commit `Albums: two-way sync with galgal-collections files`.

### Task 10: Lokales Bild ins Album – Warn-/Upload-Dialog, Einstellungen

**Files:**
- Modify: `core-cache/.../AddToAlbum.kt` (`AlbumPickerViewModel.add` prüft lokal-only Bilder), neuer Dialog `LocalOnlyAlbumDialog` in `core-cache`, `feature-settings/.../SettingsScreens.kt` + `SettingsViewModel.kt` (Collections-Ordner, Uploads-Ordner, Gerätename sichtbar), Strings in `core-cache` und `feature-settings` (`values` + `values-de`)
- Create: `core-cache/.../AlbumUploadUseCase.kt`
- Test: `core-format/src/test/.../collection/UploadPathTest.kt`

**Interfaces:**
- Produces: `fun UploadPaths.target(uploadsDir: String, albumName: String, fileName: String): String` (`/<uploadsDir>/<bereinigter Albumname>/<Datei>`; Kollision → ` (2)`-Zähler wird vom Use Case über `stat` gelöst); `AlbumUploadUseCase.upload(imageIds, album): UploadResult` lädt über `WebDavClient.uploadFile(..., lastModifiedSeconds)` hoch, setzt `markBackedUp`, ändert den Album-Eintrag auf `path`.
- Ablauf: Hinzufügen eines Bildes ohne Cloud-Kopie zu einem Album, solange Nextcloud verbunden ist → Dialog „Dieses Bild liegt nur auf diesem Gerät, andere Geräte sehen es nicht“ mit **Hochladen** / **Nur hier**; ohne Verbindung kein Dialog (Eintrag `localOnly`, später beim Verbinden unverändert nutzbar). Kindermodus: Dialog/Hinzufügen bleibt gesperrt wie bisher.

- [ ] **Step 1:** `UploadPathTest` (`sanitisesAlbumName`, `keepsExtension`, `nestsUnderUploadsDir`). FAIL → implementieren → PASS.
- [ ] **Step 2:** Dialog, Use Case, Einstellungen, Strings; Build.
- [ ] **Step 3:** Commit `Albums: local-only warning with upload offer and folder settings`.

### Task 11: Original↔Backup-Kopie abgleichen (Spec 4.1b)

**Files:**
- Create: `feature-backup/.../XmpReconcileUseCase.kt`, Pure: `core-format/.../xmp/CloudMerge.kt` + Test `CloudMergeTest.kt`
- Modify: `feature-backup/.../FolderSyncWorker.kt` (`syncFile` und Ende von `doWork`), `core-webdav/.../OnlineFolderRepository.kt` (`cloudEtag` mitschreiben, wo `listFolder` ohnehin läuft)

**Interfaces:**
- Consumes: Tasks 3, 5, 8.
- Produces:
  - `fun CloudMerge.mergeManual(localManual: List<String>, cloudManual: List<String>, lastKnownManual: List<String>): List<String>` – Drei-Wege-Vereinigung: neue Tags beider Seiten dazu, Tags, die eine Seite gegenüber `lastKnownManual` entfernt hat, fallen weg (Entfernen wandert).
  - `XmpReconcileUseCase.reconcilePair(pairId)`: für verknüpfte Bilder (`hasCloudCopy && hasLocalCopy`) die Remote-Ordner per `listFolder` abfragen, `cloudEtag` vergleichen, bei Änderung `downloadHeadWithEtag(…, 262144)` → `XmpExtract.fromBytes` → `XmpDoc.parse`; ist das Paket nicht lesbar (`ok=false` oder nicht gefunden bei Bild mit XMP-Format): nichts ändern; sonst `mergeManual`, DB (wie `XmpIndexer`) und – wenn die lokale Datei abweicht – `XmpWriteScheduler.enqueue` für das lokale Original; ETag speichern. Kindermodus: nur DB-Lesen entfällt, nichts wird geschrieben.
  - Pre-Upload in `syncFile`: bevor eine geänderte lokale Datei hochgeladen wird, XMP der Cloud-Kopie lesen und in die lokale Datei mergen (über `XmpFileAccess.write`), danach erst Bytes lesen/hashen/hochladen. Schlägt das Lesen fehl (offline), wird **nicht** hochgeladen (Datei bleibt für den nächsten Lauf offen), damit nie PC-Tags überschrieben werden.
  - `lastKnownManual` = die manuellen Tags nach dem letzten erfolgreichen Abgleich (neue Tabelle nicht nötig: `images.xmpStamp` plus DB-Stand gelten als „letzter bekannter Stand“; falls für Entfernen nötig, `xmp_last_tags TEXT` in der v20-Migration ergänzen).

- [ ] **Step 1:** `CloudMergeTest` (`tagAddedOnPcArrivesOnPhone`, `tagRemovedOnPcIsRemovedOnPhone`, `tagAddedOnPhoneIsKept`, `bothAddSameTagOnce`, `removedOnBothStaysRemoved`). FAIL → implementieren → PASS.
- [ ] **Step 2:** Use Case, Einhängen in `FolderSyncWorker` (`syncFile` und nach `SyncPairLinker.linkAll()`); Test mit `MockWebServer` für „Cloud-XMP hat zusätzlichen Tag → lokale Warteschlange bekommt das Bild“ und „offline → kein Upload“ (reine Entscheidungsfunktion, wenn der Worker sich nicht direkt testen lässt: `ReconcileDecision.decide(cloudRead: CloudRead, localChanged: Boolean)` in `core-format`).
- [ ] **Step 3:** Build; Commit `Backup: reconcile tags between original and cloud copy`.

### Task 12: Abschluss M6

**Files:**
- Modify: `~/projects/galgal/PROGRESS.md` (Abschnitt zu den neuen Formaten, Room v20, Schreibregel-Änderung „manuelle Tags sofort“, offene Punkte), `~/projects/galgal/README.md` falls Formatbeschreibung dort steht, `~/projects/galgal-linux/PROGRESS.md` (M6-Stand, was gegengelesen werden muss), `docs/superpowers/plans/…m6…` (Checkboxen abhaken)

- [ ] **Step 1:** `$GRADLE :app:assembleDebug :app:testDebugUnitTest :app:lintDebug` → BUILD SUCCESSFUL; neue Lint-Warnungen aus eigenem Code beheben (Strings in beiden Sprachen, `locales_config`).
- [ ] **Step 2:** Interop-Gegenprobe gegen galgal-linux: eine vom Handy-Code erzeugte XMP-Datei und eine Album-Datei (aus einem JVM-Test in den Scratchpad geschrieben) mit `exiv2 -pX` bzw. durch `tst_collectionfile`-ähnliches Einlesen in galgal-linux prüfen (z. B. kleines Testprogramm oder bestehende Binary `build/bin/…`); Ergebnis in `PROGRESS.md` notieren.
- [ ] **Step 3:** `PROGRESS.md`-Updates in beiden Repos; Commit im Handy-Repo `M6 done: progress notes`; im Linux-Repo `M6: plan and progress notes`.
- [ ] **Step 4:** Frischen Reviewer-Agenten (Opus) über den ganzen Branch `feature/m6-xmp-tags-albums` schicken (Review Focus oben), Befunde beheben, in `PROGRESS.md` unter „Review M6“ eintragen.
- [ ] **Step 5:** **Nicht** mergen und nicht pushen: der Nutzer entscheidet über den Merge von `feature/m6-xmp-tags-albums` nach `master`. Nicht auf Gerät/echtem Nextcloud getestet (kein Emulator, Login nur mit ausdrücklichem Okay): im Abschlussbericht ausweisen.

## Roadmap danach

M7 TV-App (`../galgal-tv`: `collections:` lesen) laut Tabelle am Ende des M1-Plans, unverändert.
