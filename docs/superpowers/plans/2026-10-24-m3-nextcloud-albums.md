# galgal-linux Meilenstein 3 (Pakete 7–8: Nextcloud, Alben + Collections-Format) – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Nextcloud-Anbindung (Login Flow v2, WebDAV, Online-Ordner, Cloud-Zeilen in der Galerie, Desktop-Client-Erkennung, Cloud-Aktionen) und Alben als lokale Tabellen mit bidirektionaler Synchronisation über die `*.galgal.json`-Dateien (Spec 4.2).

**Architecture:** Netz- und Format-Logik als Kernklassen in `src/core/` ohne QML (WebDavClient blockierend für Worker-Threads, CollectionFile/CollectionMerge rein funktional), getestet gegen einen **Fake-Nextcloud-Server** (`tests/FakeNextcloud.{h,cpp}`, QTcpServer im Testprozess). Cloud-Zeilen leben in der Tabelle `media` (neue Spalten), Alben in eigenen Tabellen; QML-Brücken in `src/app/` wie in M1/M2. Zugangsdaten nur im Schlüsselbund (QtKeychain/KWallet), nie in KConfig oder Logs.

**Tech Stack:** wie M2 plus QtNetwork (bereits gelinkt) und `qtkeychain-qt6-dev` (installiert, `find_package(Qt6Keychain)`).

**Spec:** `docs/superpowers/specs/2026-10-24-galgal-linux-design.md` §3 (Nextcloud/Zugangsdaten), §4.2, §4.3, §5.3, §6 (Online-Ordner, Alben, Galerie-Badges); Verhalten der Handy-App: `docs/handy-feature-inventory.md` (Abschnitte „Online folders", „Albums"), Kotlin in `../galgal` (`core-webdav/.../WebDavClient.kt`, `NextcloudLoginFlow.kt`, `NextcloudImageFetcher.kt`, `AlbumExporter.kt`).

## Global Constraints

- Alles aus den Global Constraints von M1 und M2 gilt weiter (Qt 6.8/KF6 6.13, `i18n()`, App-ID `org.galgal.linux`, „galgal" klein, Commits nach jedem Task auf Englisch mit Attribution, `-j2`/`-j1`-Bauregel, Tests nie auf echten Nutzerdaten).
- **Tests dürfen nie das echte Nextcloud, den echten Schlüsselbund oder `~/.config/Nextcloud` anfassen:** Netz nur gegen `FakeNextcloud` auf `127.0.0.1`, Zugangsdaten über das Interface `CredentialStore` mit Test-Fake, Desktop-Client-Config nur aus `tests/data/nextcloud.cfg`.
- Ein Konto (wie Handy). WebDAV-Basis `{server}/remote.php/dav/files/{loginName}/…`, Basic-Auth mit App-Passwort. PROPFIND `Depth: 1` mit `resourcetype`, `getcontentlength`, `getcontenttype`, `getlastmodified`, `getetag`; Range-GET für EXIF-Köpfe; PUT mit `X-OC-MTime`; MKCOL segmentweise (405 = Erfolg); DELETE (404 wird toleriert; Server-Papierkorb übernimmt).
- Server-URL kann einen Unterpfad haben (`https://host/nextcloud`); Pfade in der DB sind **dekodiert**, auf der Leitung per `QUrl::toPercentEncoding` je Segment kodiert.
- Cloud-Zeilen in `media`: `path = "nextcloud:" + remotePath`, `folder = "nextcloud:" + Elternpfad`; Spalten `source` (0 lokal, 1 nur Cloud, 2 lokal+Cloud), `remote_path`, `remote_etag`, `missing_listings`. Eine Cloud-Zeile wird erst nach **zwei** Listings ohne die Datei gelöscht; Neu-Listing höchstens alle 10 min je Ordner (außer Auswahländerung/F5).
- Album-Datei: Name `<bereinigter Albumname>.galgal.json` in `galgal-collections/` (Einstellung `collectionsFolder`, relativ zum Nutzer-Root), Format exakt wie Spec 4.2 (`format: "galgal-collection"`, `version: 1`), `path` relativ zum Ordner der Album-Datei und `/`-getrennt, **keine lokalen Pfade** in der Datei, Upload-Ziel `galgal-uploads/<Album>/` (Einstellung `uploadsFolder`), Tombstones 90 Tage, Schreiben mit `If-Match: <ETag>`, bei 412 neu laden + mergen.
- Fehler beim Netz (offline, 401, 5xx, Zertifikat) sind normale Ergebnisse: kein Absturz, nichts löschen, Anzeige „nicht verbunden", später erneut.

## Review Focus

1. **Server weg / 401 (App-Passwort widerrufen) / TLS-Fehler / Timeout mitten im Listing** → Zeilen bleiben, Statusanzeige „nicht verbunden", kein Löschen durch das Zwei-Listings-Gedächtnis. Tests in Task 3 (`tst_onlinefolders::failedListingKeepsRowsAndDoesNotCountAsMissing`) und Task 2 (`tst_webdav::unauthorizedAndOfflineAreResults`).
2. **Pfade mit Leerzeichen, `%`, `&`, `#`, Umlauten, Emoji; Server unter Unterpfad; Slash am Ende** → richtig kodiert/dekodiert, Treffer im Ordner-/Baumfilter. Tests in Task 2 (`tst_webdav::oddPathsRoundTrip`) und Task 3.
3. **Zwei Geräte ändern dasselbe Album gleichzeitig** (412, Entfernen vs. Hinzufügen, gleiche `id` in zwei Dateien, offline gewesenes Gerät nach Löschung) → nichts geht verloren, Merge deterministisch. Tests in Task 10 und 11.
4. **Albumeinträge, die sich nicht eindeutig zuordnen lassen** (gleicher Name + Größe zweimal, Datei verschoben, Collections-Ordner außerhalb des Bilderordners) → nie stillschweigend gelöscht, Anzeige „nicht verfügbar", Selbstheilung nur bei eindeutigem Treffer. Tests in Task 9.
5. **Zugangsdaten und Abbruch:** App-Passwort taucht weder in KConfig, DB noch Log/`qDebug` auf; Login-Abbruch/Timeout lässt keinen halben Zustand zurück; Trennen löscht Schlüsselbund-Eintrag, behält aber Cloud-Zeilen nicht als „lokal". Tests in Task 0 und 1.

---

## Dateistruktur (neu/geändert)

```
CMakeLists.txt / src/CMakeLists.txt   find_package(Qt6Keychain), neue Quellen
src/core/Database.cpp                 Migration v4 (Cloud-Spalten, online_folders), v5 (Alben)
src/core/CredentialStore.{h,cpp}      Interface + QtKeychain-Implementierung
src/core/NextcloudAccount.{h,cpp}     Konto (Server, loginName) in KConfig-unabhängigem Struct, URL-Helfer
src/core/LoginFlowV2.{h,cpp}          Login Flow v2 (start/poll/cancel)
src/core/WebDavClient.{h,cpp}         blockierender WebDAV-Client
src/core/OnlineFolderRepository.*     Auswahl, Listing → media-Zeilen, Zwei-Listings-Regel
src/core/CloudThumbnails.*            Thumbnails/Vollbild aus der Cloud, Cache
src/core/NextcloudClientConfig.*      nextcloud.cfg lesen, Sync-Ordner ↔ Remote-Pfad
src/core/CloudOps.*                   Rotieren, Löschen, Lokal speichern für Cloud-Medien
src/core/AlbumRepository.*            Alben/Einträge in der DB
src/core/CollectionFile.*             JSON-Format 4.2, Dateinamen, relative Pfade, Zuordnung
src/core/CollectionMerge.*            reiner Merge-Kern
src/core/CollectionSync.*             Sync mit WebDAV (ETag, Tombstones, Umbenennen)
src/core/AlbumUploader.*              Upload nach galgal-uploads, localOnly-Einträge
src/core/AlbumExporter.*              Export als Ordner/ZIP
src/app/NextcloudController.*         Login, Status, Trennen, Auswahl Online-Ordner
src/app/AlbumController.* AlbumModel.*  QML-Brücken Alben
src/qml/                              OnlineFoldersPage, AlbumsPage, AlbumPage, AddToAlbumDialog, NextcloudSettings (+ Galerie/Viewer/Main/Settings angepasst)
tests/                                FakeNextcloud, tst_credentials tst_loginflow tst_webdav tst_onlinefolders tst_cloudthumbs tst_ncclient tst_cloudops tst_albums tst_collectionfile tst_collectionmerge tst_collectionsync tst_albumupload tst_albumexport, data/nextcloud.cfg
```

---

### Task 0: FakeNextcloud, CredentialStore, Schema v4

**Files:** Create `tests/FakeNextcloud.{h,cpp}` (als Testbibliothek `fakenextcloud` in `tests/CMakeLists.txt`), `src/core/CredentialStore.{h,cpp}`, `src/core/NextcloudAccount.{h,cpp}`; Modify `src/core/Database.cpp`, `CMakeLists.txt`; Test `tests/tst_credentials.cpp`, `tests/tst_database.cpp`

**Interfaces – Produces:**
- `struct NextcloudAccount { QString server /* ohne Slash am Ende, evtl. mit Unterpfad */, loginName; QUrl davUrl(const QString &remotePath = {}) const; /* …/remote.php/dav/files/<loginName>/<kodierte Segmente> */ QString remoteFromDav(const QUrl &href) const; /* dekodiert, mit führendem „/" */ };`
- `class CredentialStore { virtual ~CredentialStore(); virtual QString password(const QString &key) = 0; virtual bool setPassword(const QString &key, const QString &value) = 0; virtual bool remove(const QString &key) = 0; static std::unique_ptr<CredentialStore> keychain(); };` Schlüssel `loginName@server`; `MemoryCredentialStore` (nur in `tests/`).
- `class FakeNextcloud : QObject` (Port frei, `QString url()`): Login Flow v2 (`POST /index.php/login/v2` → `poll.token/endpoint`, `login`-URL; `POST poll` → 404 bis `completeLogin(loginName, appPassword)` aufgerufen wurde), WebDAV unter `/remote.php/dav/files/<user>/…` mit PROPFIND (Depth 0/1, ETag je Datei), GET (+`Range`), PUT (`X-OC-MTime`, `If-Match` → 412 bei falschem ETag), MKCOL (405 wenn vorhanden), DELETE, MOVE; Basic-Auth wird geprüft (401); In-Memory-Dateibaum mit `putFile(path, bytes, mtime)`, `file(path)`, `exists(path)`, Schalter `setOffline(bool)` (Verbindung wird sofort geschlossen), `setStatusOverride(int)` und Zähler `requestCount(method)`.
- Migration v4: `ALTER TABLE media ADD COLUMN source INTEGER NOT NULL DEFAULT 0`, `remote_path TEXT`, `remote_etag TEXT`, `missing_listings INTEGER NOT NULL DEFAULT 0`; `CREATE TABLE online_folders(path TEXT PRIMARY KEY, ml_enabled INTEGER NOT NULL DEFAULT 0, last_listed_ms INTEGER NOT NULL DEFAULT 0)`; Index auf `media(remote_path)`. `MediaRecord` bekommt `source`, `remotePath`, `remoteEtag`, `missingListings` (Upsert/Lesen angepasst, lokale Zeilen unverändert).

- [x] **Step 1: Tests** – `tst_credentials`: `memoryStoreRoundTrip`; `accountDavUrlEncodesSegments` (`/Urlaub 2026/Ärger & 100%/#1.jpg` → alle Segmente `%`-kodiert, Unterpfad-Server `https://h/nextcloud` bleibt erhalten) und `remoteFromDavDecodes` (Umkehrung, auch mit Slash am Ende); `fakeServerSpeaksBasicAuth` (ohne/mit falschem Passwort 401, mit richtigem PROPFIND 207). `tst_database`: v3-DB wird auf 4 gehoben, vorhandene Zeilen haben `source==0`; frisch → `schemaVersion()==4`.
- [x] **Step 2–4:** (Zusatz: `MediaRepository::updateCloud`, `upsert` ändert die Cloud-Spalten bei Konflikt nie – ein lokaler Scan darf sie nicht zurücksetzen; `FakeNextcloud` läuft im Event-Loop des Tests, blockierende Clients drehen eine verschachtelte Schleife; `NextcloudAccount::credentialKey`) FAIL → implementieren (`QtKeychain` nur in `keychain()`, Rest ohne Abhängigkeit) → PASS.
- [x] **Step 5:** Commit `Nextcloud: fake server, credential store, schema v4`.

### Task 1: LoginFlowV2

**Files:** Create `src/core/LoginFlowV2.{h,cpp}`; Test `tests/tst_loginflow.cpp`

**Interfaces – Consumes:** `FakeNextcloud`, `NextcloudAccount`, `CredentialStore`. **Produces:** `class LoginFlowV2 : QObject { explicit LoginFlowV2(QObject* = nullptr); void start(const QString &serverUrl); void cancel(); Q_SIGNALS: void loginUrlReady(const QUrl &browserUrl); void succeeded(const NextcloudAccount &account, const QString &appPassword); void failed(const QString &message); static constexpr int kPollIntervalMs = 2000, kTimeoutMs = 20 * 60 * 1000; void setPollIntervalMs(int); /* Tests */ };` Ablauf wie Handy: POST `{server}/index.php/login/v2` → `poll.token`, `poll.endpoint`, `login`; POST `endpoint` mit `token` pollen (404 = noch nicht); Antwort `server`, `loginName`, `appPassword`. Server-URL wird normalisiert (Schema ergänzen: `https://`, Slash am Ende weg; `http://127.0.0.1` für Tests erlaubt).

- [x] **Step 1: Tests** – `loginSucceedsAfterBrowser` (Fake: `completeLogin` nach 2 Polls → `succeeded` mit richtigem Konto/Passwort, `loginUrlReady` kam vorher); `cancelStopsPolling` (nach `cancel()` keine weiteren Requests, kein Signal); `unreachableServerFails` (Fake `setOffline` → `failed` mit lesbarer Meldung); `notANextcloudFails` (Antwort ohne `poll` → `failed`); `timeoutFails` (`setTimeoutMs` per Test, ohne Warten); `urlNormalisation` (`cloud.example.org/` → `https://cloud.example.org`); `passwordNeverLogged` (Test installiert `qInstallMessageHandler`, sammelt Ausgaben, App-Passwort darf in keiner vorkommen).
- [x] **Step 2–4:** FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: login flow v2`.

### Task 2: WebDavClient

**Files:** Create `src/core/WebDavClient.{h,cpp}`; Test `tests/tst_webdav.cpp`

**Interfaces – Consumes:** `NextcloudAccount`, `FakeNextcloud`. **Produces:**
- `struct DavEntry { QString path; /* dekodiert, absolut ab Nutzer-Root */ bool isDir; qint64 size; QString contentType, etag; QDateTime modified; };` `struct DavResult { int status = 0; /* 0 = keine Verbindung */ QByteArray body; QString etag; QString error; bool ok() const; /* 2xx */ bool unauthorized() const; };`
- `class WebDavClient { WebDavClient(const NextcloudAccount&, const QString &appPassword, int timeoutMs = 30000); QList<DavEntry> list(const QString &dir, DavResult *result = nullptr); /* Depth 1, ohne den Ordner selbst */ DavResult get(const QString &path); DavResult getRange(const QString &path, qint64 from, qint64 to); DavResult put(const QString &path, const QByteArray &data, std::optional<QDateTime> mtime = {}, const QString &ifMatch = {}); DavResult mkcolRecursive(const QString &dir); /* 405 = ok */ DavResult remove(const QString &path); /* 404 = ok */ DavResult move(const QString &from, const QString &to, bool overwrite = false); DavResult stat(const QString &path); /* PROPFIND Depth 0, liefert ETag */ };` – blockierend (eigener `QNetworkAccessManager` + `QEventLoop` im aufrufenden Thread), nutzbar aus `QtConcurrent`-Threads; Auth per `Authorization`-Header; Weiterleitungen werden verfolgt; nie das Passwort loggen.

- [x] **Step 1: Tests** – `listParsesMultistatus` (Dateien und Ordner, Größe, Typ, ETag, Datum, eigener Ordner fehlt im Ergebnis); `oddPathsRoundTrip` (Pfade wie in Review Focus 2, PUT → list → GET → remove; auch bei Server mit Unterpfad); `putSendsMtimeAndIfMatch` (Fake sieht `X-OC-MTime`; falscher `ifMatch` → Status 412; richtiger → 2xx, neues ETag in `etag`); `rangeReadsHeader` (`getRange(0, 1023)` → 206 und nur 1024 Bytes); `mkcolRecursiveToleratesExisting` (zweimal, tief verschachtelt, 405 zählt als ok); `removeToleratesMissing`; `moveRenames`; `unauthorizedAndOfflineAreResults` (falsches Passwort → `unauthorized()`, `setOffline` → `status==0` mit `error`, kein Absturz, `list` liefert leere Liste und setzt `result`); `timeoutIsAResult` (Fake antwortet nicht, `timeoutMs=300`).
- [x] **Step 2–4:** (Zusatz: `put(..., onlyIfNew)` für `If-None-Match: *`; `DavResult.headers`; `remove` bildet 404 auf 204, `mkcol` 405 auf 200 ab) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: blocking WebDAV client`.

### Task 3: Online-Ordner in der Datenbank

**Files:** Create `src/core/OnlineFolderRepository.{h,cpp}`; Modify `src/core/MediaRepository.*` (Cloud-Zeilen), Test `tests/tst_onlinefolders.cpp`

**Interfaces – Consumes:** `WebDavClient::list`, Migration v4, `MediaTypes` (Endungen aus M1). **Produces:** `class OnlineFolderRepository { QStringList selected() const; void setSelected(const QStringList &remoteFolders); /* löst nichts aus */ struct RefreshResult { int added=0, updated=0, removed=0; bool failed=false; QString error; }; RefreshResult refresh(WebDavClient &dav, const QString &remoteFolder, bool force = false, qint64 nowMs = QDateTime::currentMSecsSinceEpoch()); /* rekursiv, Foto/Video nach Endung, andere Dateien ignoriert; ≥ 10 min seit last_listed_ms sonst Nulloperation außer force */ };` Regeln: neue Datei → Zeile `source=1`, `smart_ms` aus `getlastmodified` bzw. Dateiname (`MediaDates::smart`), `mtime_ms`, `size`, `remote_etag`; geänderter ETag → Zeile aktualisiert (Thumbnails invalidieren über neuen Stempel); Datei fehlt in einem Listing → `missing_listings++`, ab 2 gelöscht (Favoriten/Tags gehen mit); taucht sie wieder auf → Zähler 0; **Listing-Fehler** (Status ≠ 2xx oder 0) ändert nichts und zählt nicht als fehlend; Zeilen in nicht (mehr) ausgewählten Ordnern werden beim `setSelected` + `refresh`-Lauf entfernt, nicht aber, wenn der Server nicht erreichbar war.

- [x] **Step 1: Tests** – `firstListingCreatesCloudRows`; `etagChangeUpdatesRow`; `missingTwiceDeletes` (1× fehlt → Zeile bleibt, 2× → weg, dazwischen wieder da → Zähler 0); `failedListingKeepsRowsAndDoesNotCountAsMissing` (Fake offline/401/500 während des Listings, danach Zeile unverändert und `missing_listings==0`); `throttleTenMinutes` (zweiter Aufruf nach 9 min macht keine Requests, `force` schon, nach 11 min wieder); `deselectedFolderRowsAreRemovedOnlyWhenServerReachable`; `subfoldersAndOddNames`; `nonMediaIgnored`; `cloudRowsAppearInMediaListAndFolderFilter` (`MediaFilter.folder="nextcloud:/Fotos"` findet Zeilen inkl. Unterordner, `%`/`&`-Namen).
- [x] **Step 2–4:** (Zusatz: `refreshAll` löscht Zeilen abgewählter Ordner nur nach erfolgreichem Listing bzw. `stat("/")`; Zeilen-Präfix der Wurzel ist `nextcloud:`; zusätzlicher Test `rootFolderSelection`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: online folder listing into the media table`.

### Task 4: Cloud-Thumbnails und Vollbild

**Files:** Create `src/core/CloudThumbnails.{h,cpp}`; Modify `src/core/ThumbnailCache.*`, `src/app/ThumbnailImageProvider.cpp`, `src/app/ViewerImageProvider.cpp`; Test `tests/tst_cloudthumbs.cpp`

**Interfaces – Consumes:** `WebDavClient::get/getRange`, `ImageTransform::applyOrientation`, `MetadataReader`. **Produces:** `class CloudThumbnails { CloudThumbnails(const QString &cacheDir, std::function<std::unique_ptr<WebDavClient>()> clientFactory); QImage thumbnail(const MediaRecord &cloudRow); /* 400 px lange Kante, JPEG q75, EXIF-Rotation selbst angewendet, im Cache unter Hash(remote_path+etag+size) */ std::optional<QString> fullFile(const MediaRecord &cloudRow); /* lädt frisch (nie aus dem Thumbnail-Cache) in ein Temp-/Cache-Verzeichnis, gibt lokalen Pfad zurück */ void clear(); qint64 sizeBytes() const; void setKeepPermanently(bool); };` Ohne Verbindung: `thumbnail` gibt ein Platzhalter-/Null-Bild zurück, kein Absturz, nichts Kaputtes im Cache. `image://thumb/<id>` und `image://viewer/<id>` erkennen `source!=0` und nutzen `CloudThumbnails`.

- [x] **Step 1: Tests** – `thumbnailIs400pxAndRotated` (Fake liefert JPEG mit Orientation 6 → hochkant, lange Kante 400); `cachedByEtag` (zweiter Aufruf ohne Request, neuer ETag → neuer Request); `offlineGivesNullAndCachesNothing`; `fullFileIsFreshEveryTime`; `clearEmptiesCache`; `videoSidecarIsReadWhenPresent` (`.thumb_<video>.jpg` im Fake → wird als Video-Thumbnail genutzt; nur lesen, Erzeugen folgt mit Video in M4).
- [x] **Step 2–4:** (Abweichung: Konstruktor `(cacheDir, permanentDir, clientFactory)` – „dauerhaft speichern" schreibt in das Datenverzeichnis; die Provider bekommen `setCloud(CloudThumbnails*)`, verdrahtet wird in Task 7; Provider-Zweig nicht per Test, nur Kernklasse) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: cloud thumbnails and full images`.

### Task 5: Nextcloud-Desktop-Client erkennen

**Files:** Create `src/core/NextcloudClientConfig.{h,cpp}`; Modify `src/core/LibraryScanner.cpp`, `src/core/OnlineFolderRepository.cpp`; Test `tests/tst_ncclient.cpp`, `tests/data/nextcloud.cfg`

**Interfaces – Produces:** `struct SyncFolder { QString localPath; QString remotePath; /* ab Nutzer-Root, dekodiert */ QString server, loginName; };` `QList<SyncFolder> NextcloudClientConfig::read(const QString &cfgPath = defaultPath());` (`~/.config/Nextcloud/nextcloud.cfg`, INI mit `[Accounts]` und Schlüsseln wie `0\Folders\1\localPath`, `…\targetPath`, `0\url`, `0\dav_user`; nicht vorhanden/kaputt → leere Liste). `NextcloudClientConfig::syncRoots()` für die Bibliotheksordner-Vorschläge. **Merge-Regel:** eine lokale Datei in einem Sync-Ordner, deren `remote_path` (lokaler Pfad → Remote-Pfad) einer Cloud-Zeile entspricht, wird **eine** Zeile (`source=2`, lokaler `path`, `remote_path` gesetzt); Favoriten/Tags der Cloud-Zeile wandern auf sie, die Cloud-Zeile verschwindet; der Online-Ordner-Refresh legt für Dateien, die lokal vorhanden sind, keine zweite Zeile an.

- [x] **Step 1: Tests** – `parsesFixtureConfig` (zwei Konten/Ordner, Windows-artige `\`-Schlüssel, Prozent-kodierte Pfade); `missingOrBrokenConfigIsEmpty`; `localFileInSyncFolderBecomesLocalPlusCloud` (erst Cloud-Zeile, dann lokaler Scan → eine Zeile `source==2`, Favorit übernommen; umgekehrte Reihenfolge ebenso); `fileOutsideSyncFolderStaysLocal`; `deletingLocalCopyKeepsCloudRow` (lokale Datei verschwindet, Zeile wird wieder `source==1`).
- [x] **Step 2–4:** (Zusatz: `ScanOptions.syncFolders`, Klasse `CloudLinker` (Verknüpfen/Lösen/Zusammenführen von Favorit, Tags, Personen); der Wurzel-Aufräumschritt in `scan()` überspringt `nextcloud:`-Ordner; bereits indexierte, unveränderte Dateien werden beim ersten Scan mit Sync-Ordner nachträglich verknüpft; Tests `unchangedKnownFileGetsLinkedWhenSyncFolderAppears`, `cloudOnlyRowsSurviveALocalScan`, `localFirstThenCloudListingDoesNotDuplicate`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: desktop client sync folders merged into rows`.

### Task 6: CloudOps (Drehen, Löschen, Lokal speichern)

**Files:** Create `src/core/CloudOps.{h,cpp}`; Test `tests/tst_cloudops.cpp`

**Interfaces – Consumes:** `WebDavClient`, `Rotation`, `EditSaver`, `TrashService` (M1). **Produces:** `class CloudOps { CloudOps(WebDavClient&, MediaRepository&); enum class DeleteScope { LocalOnly, CloudOnly, Both }; struct OpResult { bool ok; QString error; }; OpResult rotate(const MediaRecord &cloudOrBoth, bool clockwise); /* Download → verlustfrei drehen → PUT mit X-OC-MTime des Originals und If-Match */ OpResult replaceFromFile(const MediaRecord&, const QString &editedLocalFile); /* für den Editor */ OpResult uploadCopy(const MediaRecord&, const QString &editedLocalFile); /* `_edit`-Name */ OpResult remove(const MediaRecord&, DeleteScope); /* Cloud: DELETE (+ `.thumb_<video>.jpg`), Zeile weg bzw. wird lokal; lokal: Papierkorb via TrashService */ OpResult saveLocally(const MediaRecord &cloudOnly, const QString &targetDir); /* Download-Ordner, Name-Kollision → `name (2).jpg`, mtime wie Server */ };` Dialogfälle der Handy-App: nur Cloud → Warnung „endgültig" (UI), lokal+Cloud → drei Optionen. Netzfehler → `ok=false`, Original und Zeile unverändert.

- [x] **Step 1: Tests** – `rotateKeepsServerMtimeAndEtagChecked` (Fake: neue Datei mit Orientation geändert, `X-OC-MTime` = alter Wert, bei fremd geändertem ETag → Abbruch mit Fehler, Datei unverändert); `removeCloudOnlyDeletesRowAndSidecar`; `removeBothAndScopes` (LocalOnly: Zeile wird `source==1`, Cloud bleibt; CloudOnly: Zeile wird `source==0`); `saveLocallyHandlesCollisionAndMtime`; `offlineOperationsFail` (jeweils `ok==false`, DB und Fake unverändert); `editedCopyUploadsWithEditSuffix`.
- [x] **Step 2–4:** (Abweichungen: `CloudOps(dav, repo, trashLocal)` – der lokale Papierkorb kommt als Funktion herein (KIO-Anbindung in Task 7); `OpResult.path`; lokal+Cloud wird beim Drehen nur lokal gedreht, der Sync-Client überträgt; Zusatztests `rotateLocalPlusCloudRotatesTheLocalCopyOnly`, `replaceFromFileKeepsMtimeAndUploadCopyUsesEditSuffix`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Nextcloud: rotate, delete and save-locally for cloud media`.

### Task 7: Nextcloud-Oberfläche

**Files:** Create `src/app/NextcloudController.{h,cpp}`, `src/qml/OnlineFoldersPage.qml`, `src/qml/NextcloudSettings.qml`; Modify `src/qml/Main.qml`, `SettingsPage.qml`, `GalleryPage.qml`, `MediaTile.qml`, `ViewerPage.qml`, `DeleteDialog.qml`, `src/app/Settings.kcfg` (`ncServer`, `ncLoginName`, `ncSelectedFolders`, `ncDownloadFolder`, `ncStoreThumbnails`, `ncOnlyUnmetered`), `src/main.cpp`, `po/`; Test `tests/tst_nextcloudcontroller.cpp`

**Interfaces – Consumes:** Tasks 0–6. **Produces:** `NextcloudController : QObject` (Singleton `NextcloudController`): `Q_PROPERTY(bool connected, QString status, QString loginName, bool loginRunning)`, `Q_INVOKABLE void login(const QString &server)`, `cancelLogin()`, `disconnectAccount()` (Schlüsselbund-Eintrag + Konto-Settings löschen; Cloud-Zeilen **und** online_folders werden entfernt, `source==2` werden wieder `source==0`), `QVariantList listFolder(const QString &remoteDir)` (für den Baum, asynchron per Signal `folderListed(dir, entries)`), `setSelectedFolders(QStringList)`, `refreshNow()`; Refresh beim Start, bei Auswahländerung und F5, sonst höchstens alle 10 min. UI: Einstellungen „Nextcloud" (Server, Verbinden, Status, Trennen, Auswahl, Download-Ordner, Thumbnails dauerhaft + Leeren), Seitenleiste „Online-Ordner" (Baum: Aufklappen links, Öffnen rechts; Blatt = Raster aus dem Listing), Kacheln mit Badges (Video, „nur Cloud", „lokal + gesichert"), Viewer-Aktionen „Lokal speichern" und Drehen/Löschen auch für Cloud (Dialog mit den drei Fällen), Banner „Nextcloud nicht verbunden".

- [x] **Step 1: Tests** – `connectStoresPasswordOnlyInCredentialStore` (nach `login` gegen Fake: Konto in Settings, Passwort nur im Fake-Store, nie in der Config-Datei); `disconnectCleansUp`; `selectionChangeTriggersRefresh`; `statusShowsOfflineAndUnauthorized`.
- [x] **Step 2–4:** (Abweichungen: Online-Ordner-Baum zeigt nur Ordner und öffnet nur gewählte Ordner (Zeilen kommen aus der DB, kein separates Raster aus dem Listing); lokaler Papierkorb bei Cloud-Löschen über `QFile::moveToTrash` ohne Eintrag in der Papierkorb-Ansicht; Bearbeiten reiner Cloud-Bilder noch nicht angebunden (`CloudOps::replaceFromFile/uploadCopy` sind fertig); Fake-Server-Hilfsprogramm `fakenextcloud_server`; Zusatz: `state`-Eigenschaft (Disconnected/Connected/Offline/Unauthorized), `SourceRole` im Raster) FAIL → implementieren → PASS.
- [x] **Step 5:** QML wie beschrieben; Screenshot-Prüfung wie in M2 (isoliertes XDG-Profil, `FakeNextcloud` als kleines Testprogramm `tests/fakenextcloud_main.cpp`, das nur im Build-Verzeichnis liegt) und nicht prüfbare Interaktionen in `PROGRESS.md`.
- [x] **Step 6:** Commit `Nextcloud: login, online folders, cloud badges and actions`.

### Task 8: Alben lokal (Schema v5, AlbumRepository)

**Files:** Modify `src/core/Database.cpp`; Create `src/core/AlbumRepository.{h,cpp}`; Test `tests/tst_albums.cpp`, `tests/tst_database.cpp`

**Interfaces – Produces:** Migration v5: `albums(id INTEGER PRIMARY KEY, uuid TEXT NOT NULL UNIQUE, name TEXT NOT NULL, created_ms INTEGER NOT NULL, modified_ms INTEGER NOT NULL, etag TEXT, remote_file TEXT, deleted_ms INTEGER, dirty INTEGER NOT NULL DEFAULT 1)`; `album_items(album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE, key TEXT NOT NULL, media_id INTEGER REFERENCES media(id) ON DELETE SET NULL, rel_path TEXT, name TEXT NOT NULL, size INTEGER, taken_at TEXT, added_ms INTEGER NOT NULL, local_only_device TEXT, PRIMARY KEY(album_id, key))`; `album_removed(album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE, key TEXT NOT NULL, removed_ms INTEGER NOT NULL, PRIMARY KEY(album_id,key))`. `struct Album { qint64 id; QString uuid, name; qint64 createdMs, modifiedMs; int itemCount; qint64 coverMediaId; }; class AlbumRepository { qint64 create(const QString &name); void rename(qint64 id, const QString &name); void addMedia(qint64 albumId, const QList<qint64> &mediaIds); /* Schlüssel: bei Cloud/Lokal+Cloud der Remote-Pfad, sonst `name|size` plus localOnly.device; setzt dirty, hebt Eintrag in album_removed auf */ void removeMedia(qint64 albumId, const QList<qint64> &mediaIds); /* schreibt Tombstone */ void deleteAlbum(qint64 id, bool alsoMedia = false); /* Grabstein: deleted_ms */ QList<Album> albums() const; QList<qint64> mediaIds(qint64 albumId) const; qint64 lastUsedAlbum() const; void setLastUsedAlbum(qint64); QList<AlbumItemInfo> items(qint64 albumId) const; /* inkl. „nicht verfügbar" (media_id NULL) */ };` Ein Medium kann in mehreren Alben sein; Bilder werden nur verknüpft, nie kopiert.

- [x] **Step 1: Tests** – `createRenameDelete` (UUID wird erzeugt und bleibt beim Umbenennen); `addIsIdempotentAndClearsTombstone`; `removeWritesTombstoneAndDirty`; `deleteLeavesGraveMarker`; `unavailableItemsStayListed` (Medium aus `media` gelöscht → Eintrag bleibt mit `media_id==NULL`, Name/Größe sichtbar); `lastUsedAlbumPersists`; `mediaInSeveralAlbums`; `cascadeOnAlbumDelete`. `tst_database`: v4→v5.
- [x] **Step 2–4:** (Abweichungen: `deleteAlbum(id)` gibt die Mitglieder zurück (statt `alsoMedia`), der Aufrufer löscht über die normalen Dialoge; `AlbumRepository(device)` kennt den Gerätenamen für localOnly-Schlüssel; Tabelle `app_state` für „zuletzt genutztes Album“; zusätzlich `get/findByUuid/albumsOf/setItemMedia/dirtyAlbums/markClean`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Albums: schema v5 and repository`.

### Task 9: CollectionFile (Format 4.2, Zuordnung)

**Files:** Create `src/core/CollectionFile.{h,cpp}`; Test `tests/tst_collectionfile.cpp`

**Interfaces – Produces:** `struct CollectionItem { QString path /* relativ, leer = null */, name; qint64 size = 0; QString takenAt; QString addedAt; QString localOnlyDevice; /* leer = null */ };` `struct CollectionRemoved { QString path; QString removedAt; };` `struct Collection { QString id, name, createdAt, modifiedAt, modifiedBy; QList<CollectionItem> items; QList<CollectionRemoved> removed; bool deleted = false; QString deletedAt; };` `namespace CollectionFile { QByteArray toJson(const Collection&); /* Format/Version/Felder wie Spec 4.2, ISO-8601 UTC mit Z */ std::optional<Collection> fromJson(const QByteArray&, QString *error); /* unbekannte Felder werden toleriert, Version > 1 → Fehler */ QString fileName(const QString &albumName); /* bereinigt (/ \ : * ? " < > | und Steuerzeichen → _, getrimmt, max. 120 Zeichen, leer → „Album"), Endung .galgal.json */ QString relativePath(const QString &collectionsDir, const QString &remoteFile); /* z.B. "../Fotos/2026/IMG_0001.jpg" */ QString resolvePath(const QString &collectionsDir, const QString &relPath); /* Gegenstück, normalisiert `..` */ enum class MatchKind { ByPath, ByLink, ByNameSizeDate, Ambiguous, None }; struct Match { MatchKind kind; qint64 mediaId = 0; }; Match match(const CollectionItem&, const QString &collectionsDir, const MediaIndexView &index); }` (`MediaIndexView`: abstrakte Abfrage `byRemotePath`, `byNameSize` – im Test ein Fake). Reihenfolge der Zuordnung exakt Spec 4.2: (1) aufgelöster Pfad = Remote-Pfad einer Zeile, (2) bekannte Verknüpfung lokal↔Cloud (Zeile mit `source==2`), (3) `name`+`size`(+`takenAt`) eindeutig; nicht eindeutig → `Ambiguous`, nichts wird zugeordnet. **Selbstheilung:** `healedPath(item, match, collectionsDir)` liefert den neuen relativen Pfad nur bei eindeutigem Treffer über (3).

- [x] **Step 1: Tests** – `roundTripKeepsEverything` (Umlaute, Emoji, `localOnly`, `removed`, Grabstein-Datei `{"id","deleted":true,"deletedAt"}`); `futureVersionIsRejectedUnknownFieldsTolerated`; `fileNameSanitising` (`Urlaub 2026`, `a/b:c`, 300 Zeichen, nur Punkte, Emoji); `relativeAndResolveAreInverse` (Collections-Ordner im Bilderordner, daneben, außerhalb mit `../..`; Pfade mit `%`, Leerzeichen, `#`); `matchOrder` (Pfad gewinnt vor Name+Größe); `ambiguousNameAndSizeIsNotMatched` (zwei Zeilen gleicher Name+Größe → `Ambiguous`, Eintrag bleibt erhalten); `selfHealingOnlyWhenUnique`; `movedPicturesFolderKeepsRelativePathsValid`.
- [x] **Step 2–4:** (Ruling: `removed`-Einträge tragen `path` relativ wie `items` (die Spec zeigt dort einen absoluten Pfad – für den Schlüsselvergleich muss er gleich sein), bei localOnly-Einträgen zusätzlich `name`/`size`/`device`; `MediaIndexView`/`MediaCandidate` als Abfrageschnittstelle; `MatchKind` hat zusätzlich `ByLink` und `ByNameSizeDate`; `healedPath(item, match, dir, index)`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Albums: collection file format and matching`.

### Task 10: CollectionMerge

**Files:** Create `src/core/CollectionMerge.{h,cpp}`; Test `tests/tst_collectionmerge.cpp`

**Interfaces – Consumes:** `Collection` (Task 9). **Produces:** `Collection CollectionMerge::merge(const Collection &local, const Collection &remote, const MergeContext &ctx);` mit `struct MergeContext { QDateTime now; QString device; bool localChangedSinceLastSync; QDateTime lastSyncAt; };` Regeln (Spec 4.2): Vereinigung der `items` nach Schlüssel (`path`, sonst `localOnly.device+name+size`); `removed` mit `removedAt` > `addedAt` gewinnt; Tombstones älter als 90 Tage werden verworfen; `name` und `modifiedAt` von der jüngeren Seite; `deleted`: Löschung gewinnt, außer das lokale Gerät hat seit `lastSyncAt` Änderungen nach `deletedAt` (dann lebt das Album mit den lokalen Änderungen weiter); zwei Dateien mit gleicher `id` → `QList<Collection> pickByModified(...)`: die mit größerem `modifiedAt` gewinnt, die andere wird zum Löschen gemeldet. Reihenfolge der Ausgabe deterministisch (nach `addedAt`, dann Schlüssel).

- [x] **Step 1: Tests** – `unionByKey`; `removedBeatsOlderAdd`; `addAfterRemoveWins`; `tombstonesOlderThan90DaysDropped`; `deleteWinsWithoutLocalChanges`; `localChangesAfterDeleteKeepAlbumAlive`; `sameIdNewestModifiedWins`; `localOnlyKeyedByDevice` (zwei Geräte, gleicher Name+Größe → zwei Einträge); `mergeIsCommutativeForItems` (a⊕b == b⊕a bei Einträgen/Tombstones) und `mergeIsIdempotent`.
- [x] **Step 2–4:** (Abweichung: `newestIndex(QList<Collection>)` statt `pickByModified`; ein lokal gelöschtes Album lebt auch dann weiter, wenn die Gegenseite danach geändert hat (Spiegelfall der Spec-Regel); Zusatztest `nameFromTheNewerSide`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Albums: merge core`.

### Task 11: CollectionSync mit WebDAV

**Files:** Create `src/core/CollectionSync.{h,cpp}`; Test `tests/tst_collectionsync.cpp`

**Interfaces – Consumes:** `WebDavClient`, `AlbumRepository`, `CollectionFile`, `CollectionMerge`, `MediaRepository`. **Produces:** `class CollectionSync { CollectionSync(WebDavClient&, AlbumRepository&, const QString &collectionsDir, const QString &deviceName); struct Result { int pulled=0, pushed=0, merged=0, deleted=0, conflicts412=0; bool offline=false; QString error; }; Result syncAll(); /* PROPFIND des Collections-Ordners, neue/geänderte Dateien (ETag) laden und in die DB mergen, dirty Alben schreiben (If-Match, bei 412 neu laden + mergen, max. 5 Versuche) */ Result syncAlbum(qint64 albumId); };` Verhalten: fehlender Ordner → `mkcolRecursive`; neues lokales Album → Datei anlegen (`If-None-Match: *` bzw. `exists`-Prüfung, Namenskollision → `Name (2)`); Umbenennen → neue Datei schreiben (gleiche `id`), alte per `remove` bzw. `move`; Löschen → Grabstein-Datei schreiben (90 Tage), Grabsteine anderer Geräte löschen das lokale Album nach Merge-Regel; Einträge, die lokal nicht zuordenbar sind, bleiben in der DB als „nicht verfügbar"; Selbstheilung korrigiert `path` beim nächsten Schreiben; offline → `offline=true`, Alben bleiben `dirty`.

- [x] **Step 1: Tests** – `newAlbumIsUploaded`; `remoteAlbumIsPulledAndResolved` (Datei im Fake → Album + Zuordnung zu vorhandenen Cloud-Zeilen); `twoDevicesEditingConcurrently` (zwei `CollectionSync`-Instanzen mit eigener DB, beide ändern, `If-Match` → 412 → Merge, Endzustand identisch und vollständig); `renameKeepsIdAndReplacesFile`; `deleteWritesGraveAndOtherDeviceFollows`; `offlineAlbumsStayDirtyAndSyncLater`; `unauthorizedIsReportedNotThrown`; `unresolvableItemsSurvive`; `sameIdTwoFilesNewestWins` (die ältere Datei wird entfernt); `tombstoneRemovalAfter90Days`.
- [x] **Step 2–4:** (Abweichungen: Zeitstempel in den Dateien mit Millisekunden (`ISODateWithMs`, Millisekunden-Gleichstand bei „entfernt vs. hinzugefügt“ vermeiden); `AlbumRepository` um `replaceContents/setDeleted/purge/removedOf/createRemote/setDirty/setRemote/allIncludingDeleted` erweitert; `syncAlbum` ruft den vollständigen Sync auf (ETag-Prüfung macht ihn billig); Umbenennen = neue Datei (If-None-Match) + Entfernen der alten statt MOVE; Zwei-Geräte-Tests wechseln die globale Datenbank per `Database::open`; Zusatztests `oldGravesAreCleanedUp`, `foreignFilesInTheFolderAreIgnored`) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Albums: WebDAV sync with ETag merge`.

### Task 12: Nur lokal liegende Bilder (Upload oder localOnly)

**Files:** Create `src/core/AlbumUploader.{h,cpp}`; Test `tests/tst_albumupload.cpp`

**Interfaces – Produces:** `class AlbumUploader { AlbumUploader(WebDavClient&, AlbumRepository&, MediaRepository&, const QString &uploadsDir); static bool isLocalOnly(const MediaRecord&); /* source==0 */ struct Result { int uploaded=0, linkedLocalOnly=0, failed=0; }; Result add(qint64 albumId, const QList<qint64> &mediaIds, Decision decision); /* enum class Decision { Upload, LocalOnly } */ };` Upload nach `galgal-uploads/<Album>/<Dateiname>` (Kollision → `name (2).jpg`, gleicher Inhalt/Größe+Name → wiederverwenden), `X-OC-MTime` = Datei-mtime, danach wird die lokale Zeile `source=2` mit `remote_path` und der Albumeintrag bekommt `path`; `LocalOnly` → Eintrag mit `localOnlyDevice` (kein lokaler Pfad in der Datei); offline → Upload scheitert → Eintrag wird **nicht** stillschweigend `localOnly`, sondern `failed` gemeldet (UI fragt erneut).

- [x] **Step 1: Tests** – `uploadCreatesFileWithMtimeAndLinksRow`; `localOnlyEntryHasDeviceAndNoPath`; `collisionGetsSuffix`; `offlineUploadFailsAndAddsNothing`; `cloudMediaIsAddedWithoutUpload`; `serializedFileContainsNoLocalPath` (JSON der Datei enthält weder den lokalen Pfad noch `/home`).
- [x] **Step 2–4:** (Zusatz: gleiche Datei (Name + Größe) im Upload-Ordner wird wiederverwendet statt neu hochgeladen; Upload liest die Datei komplett in den Speicher – für sehr große Videos später streamen) FAIL → implementieren → PASS.
- [x] **Step 5:** Commit `Albums: upload or keep local-only entries`.

### Task 13: Album-Oberfläche

**Files:** Create `src/app/AlbumController.{h,cpp}`, `src/app/AlbumModel.{h,cpp}`, `src/qml/AlbumsPage.qml`, `AlbumPage.qml`, `AddToAlbumDialog.qml`; Modify `Main.qml` (Seitenleiste „Alben"), `GalleryPage.qml` (Auswahl-Aktion „Zu Album"), `ViewerPage.qml` (Aktion „Zu Album"), `MediaGridModel.*` (Filter `albumId`), `SettingsPage.qml` (Collections-Ordner, Upload-Ordner), `Settings.kcfg` (`collectionsFolder`=`galgal-collections`, `uploadsFolder`=`galgal-uploads`), `main.cpp`, `po/`; Test `tests/tst_albumcontroller.cpp`

**Interfaces – Consumes:** Tasks 8, 11, 12. **Produces:** `AlbumController` (Singleton): `Q_INVOKABLE qint64 createAlbum(const QString&)`, `addToAlbum(qint64 albumId, const QList<qint64> &ids)` (prüft lokal-only → Signal `localOnlyDecisionNeeded(albumId, ids)`; UI zeigt „Dieses Bild liegt nur auf diesem Gerät, andere Geräte sehen es nicht" mit „Hochladen" / „Nur hier"), `decideLocalOnly(albumId, ids, bool upload)`, `removeFromAlbum`, `renameAlbum`, `deleteAlbum(id, bool alsoFiles)` (mit Dateien über den normalen Löschdialog), `syncNow()`; Sync läuft nach jeder Änderung, beim Start und alle 10 min im Hintergrund-Thread, Status „offline" im Albumbereich. `AlbumModel`: Kreis-Raster (Cover, Name, Anzahl). Album-Detail = `GalleryPage { albumId }`; nicht verfügbare Einträge als graue Kacheln „nicht verfügbar" mit Name; zuletzt genutztes Album im Dialog vorausgewählt, „Neu anlegen" inline.

- [x] **Step 1: Tests** – `addToAlbumAsksForLocalOnly`; `lastUsedAlbumIsPreselected`; `deleteAlbumAlsoFilesGoesThroughTrash`; `syncRunsAfterChangeAndReportsOffline`; `albumFilterInGridModel` (`tst_gridmodel`: `albumId` zeigt nur Mitglieder, nicht verfügbare werden als Platzhalterzeilen mitgezählt).
- [x] **Step 2–4:** (Abweichungen: nicht verfügbare Albumeinträge sind keine grauen Kacheln, sondern ein Hinweisbalken „n Einträge nicht verfügbar“ mit Namen (`unavailableCount/Names`); Album-Detail ist `GalleryPage { albumId }`; `AlbumController.deleteAlbum(id, alsoFiles)` meldet die Mitglieder per Signal, die normalen Löschdialoge laufen in `Main.qml`; Zusatz-Eigenschaften `syncState/syncStatus`; Ordner-Einstellungen `collectionsFolder`/`uploadsFolder`) FAIL → implementieren → PASS.
- [x] **Step 5:** QML wie beschrieben; Screenshot-Prüfung wie in M2; Rest in `PROGRESS.md`.
- [x] **Step 6:** Commit `Albums: pages, add-to-album and sync wiring`.

### Task 14: Export (Ordner/ZIP)

**Files:** Create `src/core/AlbumExporter.{h,cpp}`; Modify `AlbumPage.qml`; Test `tests/tst_albumexport.cpp`

**Interfaces – Produces:** `class AlbumExporter { AlbumExporter(AlbumRepository&, CloudThumbnails*/WebDavClient*); struct Result { int exported=0, skipped=0, failed=0; QString path; }; Result toFolder(qint64 albumId, const QString &targetDir, std::function<bool(int,int)> progress); /* Unterordner = Albumname (bereinigt) */ Result toZip(qint64 albumId, const QString &zipPath, std::function<bool(int,int)> progress); /* gespeichert, nicht komprimiert („stored") */ };` Cloud-Elemente werden temporär geladen und danach entfernt; nicht verfügbare Einträge zählen als `skipped`; Abbruch über `progress` lässt keine halbe ZIP-Datei zurück; Namenskollisionen → Suffix.

- [x] **Step 1: Tests** – `folderExportCopiesLocalAndCloud`; `zipIsStoredAndReadable` (ZIP wird mit `unzip -t` bzw. einem eigenen Mini-Leser geprüft, Methode 0); `cancelRemovesPartialZip`; `unavailableItemsAreSkipped`; `oddAlbumNames`.
- [x] **Step 2–4:** (Abweichungen: Ergebnis hat `cancelled`/`error`; ZIP-Einträge liegen unter `<Albumname>/`; ein Abbruch des Ordner-Exports lässt das bereits Kopierte stehen (normaler Ordner); `AlbumController.exportToFolder/exportToZip/cancelExport` mit Fortschrittssignalen, Menüpunkte in der Album-Galerie; Test prüft die ZIP zusätzlich mit `unzip -t`) FAIL → implementieren (ZIP-Schreiber selbst, Methode „stored", CRC32) → PASS.
- [x] **Step 5:** Commit `Albums: export as folder or ZIP`.

### Task 15: Abschluss Meilenstein 3

- [x] **Step 1:** Voll-Build im Hintergrund mit `-j1`, danach `ctest --test-dir build --output-on-failure` → alle grün, keine Warnungen aus eigenem Code.
- [x] **Step 2:** Neue Strings extrahieren (C++ als C++, QML als JavaScript, Keywords aus `PROGRESS.md`), `po/de/galgal-linux.po` ergänzen, `msgfmt -c` ohne Fehler.
- [x] **Step 3:** (Nicht erfolgt: es gab keine Anweisung, gegen einen echten Server zu testen.) Gegen einen **echten** Nextcloud-Server nur auf ausdrückliche Anweisung des Nutzers prüfen (Login, Listing, Album-Sync); ohne diese Anweisung nur Fake. Messungen: Listing von 2000 Dateien (Fake), Thumbnail-Erzeugung für 200 Cloud-Bilder, Album-Sync mit 500 Einträgen; in `PROGRESS.md`.
- [x] **Step 4:** `PROGRESS.md` aktualisieren, Commit `M3 done: progress notes and German translation`. Danach frischen Reviewer über M3 schicken (Review Focus oben), Befunde beheben, Plan für Meilenstein 4 schreiben.

---

## Folgemeilensteine

Siehe Tabelle am Ende von `2026-10-24-m1-gallery-viewer.md` (M4–M7 unverändert; M2 erledigt). Die Handy-/TV-Umbauten (M6/M7) setzen das in Task 9–11 festgelegte Dateiformat voraus – Änderungen daran sind **Nutzerentscheidungen** und kosten Arbeit in allen drei Repos.
