# galgal-linux – Design

Stand: 2026-10-24 · Status: Entwurf zur Freigabe

## 1. Absicht

galgal-linux ist die KDE-Desktop-Version der Android-Galerie `../galgal` (im Folgenden „Handy-App").
Ziel ist **Funktionsgleichheit** mit der Handy-App, aber zugeschnitten auf das, was am PC besser geht
als am Handy (Nutzeraussage): Bilder anschauen und durchstöbern, taggen, drehen, Kontrast & Co.
nachbearbeiten, sortieren, Alben anlegen.

Zielsystem vorerst nur dieses Gerät: Debian 13 (trixie), KDE Plasma 6.3, Qt 6.8, KF6 6.13.

Die Bilder liegen **lokal und in Nextcloud**. Tags und Alben müssen geräteübergreifend funktionieren –
was am PC getaggt oder in ein Album gelegt wird, taucht auf dem Handy (und Alben auch auf dem TV) auf.
Dafür werden **alle drei galgals** (Handy, TV, Linux) auf ein gemeinsames Format umgebaut (Abschnitt 4).

## 2. Ziele, Nicht-Ziele, Anti-Ziele

**Ziele**
- Alle Funktionen der Handy-App (Inventar: Abschnitt 6), sinnvoll auf Desktop übertragen.
- Natives KDE-Gefühl: Kirigami, Breeze, Systemfarben/Dark-Mode, Tastatur- und Mausbedienung.
- Tags in den Bilddateien (XMP), Alben als Dateien in Nextcloud – lesbar von allen galgals.
- Offline-first wie die Handy-App: Anzeigen, Suchen, Taggen, ML-Analyse ohne Netz.

**Nicht-Ziele**
- Paketierung für andere Distributionen / Flatpak (später).
- Synchronisation der ML-Daten (Gesichtscluster, Embeddings, OCR) zwischen Geräten – nur Tags und Alben.
- Code-Sharing mit der Kotlin/Android-App (anderer Stack, nur Verhalten wird nachgebaut).

**Anti-Ziele (wäre ein Fehlschlag, auch wenn es „funktioniert")**
- Metadaten-Schreiben verändert Datei-Zeitstempel (bindende Regel der Handy-App gilt auch hier).
- Eine Album- oder Tag-Änderung auf einem Gerät löscht stillschweigend Änderungen eines anderen Geräts.
- Fremde Tools (digiKam, Dolphin, Lightroom) sehen danach kaputte oder doppelte Metadaten.
- Ein fehlgeschlagenes Nextcloud-Listing löscht lokale Index-Daten (Lehre aus Handy-Commit 6965f93).

## 3. Technik (meine Wahl, nicht vom Nutzer entschieden)

| Bereich | Wahl |
|---|---|
| Sprache/UI | C++20, Qt 6, QML mit **Kirigami** (+ Kirigami Addons) |
| Build | CMake + extra-cmake-modules (ECM), KDE-Konventionen (`KDEInstallDirs`, `.desktop`, AppStream) |
| Datenbank | SQLite über QtSql, FTS5 für OCR/Tag-Volltext |
| Dateiüberwachung | `KDirWatch` (inotify) auf die Bibliotheksordner |
| Thumbnails | eigener Cache unter `~/.cache/galgal-linux/thumbs` (QImageReader mit scaled size, EXIF-Rotation); HEIC/AVIF über `kimageformats`/libheif |
| Metadaten | **exiv2** (EXIF lesen, XMP lesen/schreiben), mtime per `utimensat` zurücksetzen |
| Video | QtMultimedia (FFmpeg-Backend); Video-Editor (Trim/Crop) über `ffmpeg`-CLI |
| Karte | QtLocation mit OSM-Plugin, eigenes Bildschirm-Clustering wie Handy-App |
| Gesichter | OpenCV DNN: **YuNet** (Detektion) + **SFace** (128-dim Embedding), Cosine-Clustering |
| Auto-Tags | OpenCV DNN mit EfficientNet-Lite (ONNX, ImageNet-Labels – gleiche Label-Welt wie Handy) |
| OCR | Tesseract (deu+eng) |
| Nextcloud | QtNetwork: Login Flow v2, WebDAV (PROPFIND/GET/PUT/MKCOL/DELETE/MOVE), `X-OC-MTime` |
| Zugangsdaten | KWallet über QtKeychain |
| Einstellungen | KConfig (`~/.config/galgal-linuxrc`) |
| Papierkorb | freedesktop-Papierkorb über KIO (`KIO::trash`) – sichtbar in Dolphin |
| Hintergrundarbeit | `QThreadPool`/Worker-Threads in der App; kein Daemon (Analyse läuft, solange die App offen ist) |

ML-Embeddings vom PC sind **nicht** kompatibel mit denen vom Handy (FaceNet-TFLite) – unkritisch, da
Gesichtsdaten nicht geräteübergreifend geteilt werden (Nicht-Ziel). Personen-*Namen* können über die
Bild wandern (Nutzerentscheidung, Abschnitt 4.1a).

## 4. Gemeinsames Format für alle drei galgals (Nutzerentscheidung)

### 4.1 Tags in den Bilddateien (XMP)

- Geschrieben werden **drei Stellen**, damit alle Programme sie verstehen:
  1. `dc:subject` (Bag) – Standard, lesen Dolphin/Baloo, digiKam, Lightroom, Nextcloud Memories.
  2. `lr:hierarchicalSubject` nur bei hierarchischen Tags (vorerst keine – nicht schreiben).
  3. `galgal:Tags` (bestehender eigener Namespace `https://galgal.app/xmp/1.0/` der Handy-App) mit
     Label, Confidence, AppVersion – bleibt für ML-Tags mit Konfidenz.
- **Lesen** (alle galgals mit Tag-Funktion): beim Indexieren `dc:subject` ∪ `galgal:Tags` → Tags.
  `dc:subject`-Einträge ohne galgal-Eintrag werden als MANUAL übernommen.
- **Manuelle Tags am PC** werden sofort in die Datei geschrieben (Einstellung, Default an), Zeitstempel
  bleiben erhalten. Bei Cloud-only-Bildern: herunterladen, schreiben, hochladen mit `X-OC-MTime`.
- **ML-Tags/Gesichter/OCR** werden wie auf dem Handy nur über den manuellen „Jetzt schreiben"-Knopf
  in die Dateien geschrieben (bindende Handy-Regel übernommen).
- Entfernt der Nutzer einen Tag, wird er auch aus `dc:subject` und `galgal:Tags` entfernt.
- **ML-Tags landen nur in `galgal:Tags`, nie in `dc:subject`** (meine Wahl): sonst füllen ImageNet-Labels
  mit niedriger Konfidenz Dolphin/digiKam/Memories, und ein anderes Gerät würde sie als MANUAL importieren.
- **Die Datei ist die Wahrheit für MANUAL-Tags** (meine Wahl): beim Re-Index ersetzt der Datei-Inhalt
  (`dc:subject`) die MANUAL-Tags des Bildes in der DB – so wandert auch das Entfernen. AUTO-Tags werden
  vom Re-Index nie entfernt (fehlen in der Datei legitim, weil nur per Knopf geschrieben).
- **Änderungserkennung trotz erhaltener mtime:** PC lokal über `ctime` (ändert sich beim Schreiben
  immer), Cloud über ETag aus PROPFIND. Handy siehe 4.3.
- **Immer zusammenführen, nie ersetzen:** jeder Schreiber (PC und Handy) liest das vorhandene XMP-Paket,
  ändert nur `dc:subject` bzw. `galgal:*` und schreibt zurück. Das bestehende Komplett-Ersetzen der
  Handy-App (`MetadataWriteUseCase`) wird dafür umgebaut (XMP-Bibliothek, Read-Modify-Write).
- **Formate:** geschrieben wird in JPEG, PNG, WebP, TIFF (exiv2). HEIC/HEIF und Videos: keine
  Sidecar-Dateien (meine Wahl) – Tags bleiben dort nur in der DB, der Detailbereich zeigt einen Hinweis
  „Tags nur in galgal gespeichert".
- **Massenänderungen** (Tag umbenennen/zusammenführen, Mehrfachauswahl taggen) und Cloud-Dateien gehen
  in eine persistente Schreibwarteschlange (DB-Tabelle, Hintergrund, Wiederholung bei Fehlern,
  Fortschritt in der Statusleiste) – die DB ist sofort aktuell, die Dateien folgen.
- Andere XMP-Inhalte der Datei bleiben unangetastet (exiv2 merged, kein Komplett-Ersetzen des Pakets).

### 4.1a Personennamen im Bild (Nutzerentscheidung)

- Benannte Gesichter werden als **MWG-Regionen** geschrieben (`mwg-rs:Regions`, `Type=Face`,
  `Name`, `Area` normiert x/y/w/h mit Mittelpunkt-Koordinaten laut MWG) – Standard, den digiKam,
  Lightroom und Nextcloud Memories lesen. `galgal:Faces` bleibt zusätzlich (Konfidenz, App-Version).
- Namen sind Nutzereingaben → wie manuelle Tags **sofort** (über die Schreibwarteschlange) in alle Bilder
  des Clusters geschrieben (meine Wahl). Unbenannte Gesichter werden nicht geschrieben.
- **Lesen:** beim Indexieren werden MWG-Regionen mit Namen übernommen. Erkennt das Gerät selbst ein Gesicht,
  das die Region überlappt (IoU ≥ 0,5), bekommt sein Cluster den Namen, sofern er noch keinen hat; bei
  abweichendem Namen gewinnt der lokale, Konflikt kommt ins Protokoll. Ohne eigene Erkennung erscheint
  der Name trotzdem in Details und Suche.
- Umbenennen einer Person = alle betroffenen Dateien neu schreiben (Warteschlange).

### 4.1b Handy-Original und Backup-Kopie (Nutzerentscheidung: Variante A)

Ein Handyfoto existiert als Original auf dem Handy und als Backup-Kopie in Nextcloud (verknüpfte Zeile).
- Das Handy liest bei verknüpften Zeilen auch das XMP der **Cloud-Kopie** (Range-Request auf den Header,
  ausgelöst bei geändertem ETag) und übernimmt neue/entfernte manuelle Tags und Namen.
- Es **schreibt sie danach ins Original** (Merge, mtime erhalten), damit beide Kopien gleich sind.
- Vor jedem Backup-Upload einer geänderten Datei wird zuerst das XMP der Cloud-Kopie hineingemerged,
  damit ein Upload nie PC-Tags überschreibt.
- Gleiches Prinzip am PC für Dateien im Nextcloud-Desktop-Sync-Ordner: dort erledigt der Client das
  Hochladen, galgal-linux schreibt nur die lokale Datei.

### 4.2 Alben als Dateien in Nextcloud

Symlinks sind nicht möglich (Nextcloud-WebDAV kann keine anlegen, der Desktop-Client überspringt sie).
Stattdessen **eine JSON-Datei pro Album** im Ordner `galgal-collections/` (Pfad in den Einstellungen
änderbar, relativ zum Nextcloud-Benutzer-Root; alle Geräte müssen denselben Pfad eingestellt haben).

Dateiname: Albumname, für Dateisysteme bereinigt, Endung `.galgal.json`
(z.B. `galgal-collections/Urlaub 2026.galgal.json`).

```json
{
  "format": "galgal-collection",
  "version": 1,
  "id": "6f1c2b7e-…",                  // UUID, überlebt Umbenennen
  "name": "Urlaub 2026",
  "createdAt": "2026-10-24T12:00:00Z",
  "modifiedAt": "2026-10-24T12:30:00Z",
  "modifiedBy": "galgal-linux@pc",
  "items": [
    {
      "path": "../Fotos/2026/IMG_0001.jpg", // relativ zum Ordner der Album-Datei, null wenn nur lokal
      "name": "IMG_0001.jpg",
      "size": 3481234,                       // Bytes
      "takenAt": "2026-07-01T10:22:13",      // EXIF, lokale Zeit wie in EXIF, optional
      "addedAt": "2026-10-24T12:01:00Z",
      "localOnly": null                      // oder {"device": "galgal-linux@pc"} – kein lokaler Pfad in der Datei
    }
  ],
  "removed": [ { "path": "/Photos/2026/IMG_0002.jpg", "removedAt": "2026-10-24T12:05:00Z" } ]
}
```

**Relative Pfade (Nutzerentscheidung):** `path` ist relativ zum Ordner der Album-Datei (wie bei
Playlists, `/`-getrennt, URL-unkodiert). Liegt der Collections-Ordner im Bilderordner, überlebt alles ein
Verschieben des ganzen Bilderordners ohne Änderung. Liegt er außerhalb (Default `galgal-collections/` im
Nextcloud-Root), greift die **Selbstheilung**: nicht auflösbarer Pfad → Zuordnung über (3) unten →
eindeutiger Treffer → `path` wird beim nächsten Schreiben korrigiert (meine Wahl).

**Zuordnung auf einem Gerät** (Reihenfolge): (1) `path` (aufgelöst gegen den Collections-Ordner) = Cloud-Pfad einer bekannten Zeile;
(2) bekannte Verknüpfung lokal↔Cloud (Handy: Sync-Paar-Link; PC: Nextcloud-Sync-Ordner, 5.3);
(3) `name` + exakte `size` + ggf. `takenAt` eindeutig → lokale Zeile. Nicht eindeutig → nicht zuordnen,
Eintrag bleibt in der Datei erhalten und wird angezeigt als „nicht verfügbar" (nie stillschweigend gelöscht).

**Zusammenführen bei gleichzeitiger Änderung:** vor jedem Schreiben neu laden (ETag), dann
Vereinigung der `items` nach Schlüssel (`path`, sonst `localOnly.device+name+size`; den lokalen Pfad
hält nur die DB des jeweiligen Geräts); ein Eintrag in `removed`
mit `removedAt` > `addedAt` gewinnt. Schreiben mit `If-Match: <ETag>`; bei 412 erneut laden + mergen.
Tombstones älter als 90 Tage werden beim Schreiben verworfen.
Umbenennen: neue Datei schreiben (gleiche `id`), alte per `MOVE` ersetzen. Album löschen: die Datei bleibt
als Grabstein `{"id", "deleted": true, "deletedAt"}` stehen (90 Tage, dann entfernt), damit ein offline
gewesenes Gerät das Album nicht aus seinem Cache wiederbelebt. Hat ein Gerät seit seiner letzten Sync
(gespeichertes ETag je Album) eigene Änderungen nach `deletedAt`, gewinnen die Änderungen (Album lebt
mit neuer Datei weiter), sonst die Löschung. Zwei Dateien mit gleicher `id` → die neuere `modifiedAt` gewinnt.

**Nur lokal liegendes Bild ins Album (Nutzerentscheidung):** galgal warnt („Dieses Bild liegt nur auf
diesem Gerät, andere Geräte sehen es nicht") und fragt, ob es hochgeladen werden soll.
- Ja → Upload in den einstellbaren Ordner `galgal-uploads/<Album>/` (meine Wahl), `X-OC-MTime`,
  danach Eintrag mit `path`.
- Nein → Eintrag mit `localOnly`, nur auf diesem Gerät sichtbar.

**Ohne Nextcloud-Verbindung:** Alben werden lokal in der DB geführt und beim nächsten Verbinden als Datei
angelegt bzw. gemergt.

### 4.3 Änderungen pro galgal

| | Tags (4.1) | Alben (4.2) |
|---|---|---|
| **galgal-linux** | lesen + schreiben (neu) | lesen + schreiben (neu) |
| **galgal (Handy)** | beim Indexieren `dc:subject`/`galgal:Tags`/MWG-Regionen lesen (lokal: Datei; Cloud: XMP aus Header-Range); Metadaten-Schreiben als XMP-Merge mit `dc:subject` + MWG; manuelle Tags/Namen sofort schreiben; Abgleich Original ↔ Backup-Kopie (4.1b) | Albumtabellen bleiben als lokaler Cache, bidirektionale Sync mit den JSON-Dateien; Einstellung für Collections-Ordner; Warn-/Upload-Dialog bei lokalen Bildern; DB-Migration (Album-`uuid`, Item-Metadaten, Tombstones) |
| **galgal-tv** | – (kein Tagging) | nur lesen: der Nutzer legt eine öffentliche Nur-Lesen-Freigabe für `galgal-collections/` an, neuer YAML-Schlüssel `collections: <url>` (bravia-screensaver ignoriert ihn – beim Umbau prüfen); Alben-Datei darüber lesen; Einträge auflösen, wenn ihr Pfad unter einer konfigurierten Freigabe liegt (Abgleich über Pfad-Endung ab Freigabe-Ordnername); Rest still ausblenden. Album erscheint in der Seitenleiste und in der Diashow. |

Die Handy- und TV-Umbauten folgen den Konventionen jener Repos (PROGRESS.md, `android-dev`-Skill,
Strings EN+DE) und werden dort committet.

## 5. Desktop-Anpassungen (Abweichungen von der Handy-App – meine Wahl)

1. **Bibliothek statt MediaStore:** Einstellung „Bibliotheksordner" (Default `~/Bilder`, `~/Videos`,
   plus erkannter Nextcloud-Sync-Ordner). Initialer Scan + `KDirWatch`-Delta, Abgleich über mtime/Größe.
2. **Papierkorb:** freedesktop-Trash via KIO statt Android-System-Trash; „Papierkorb"-Ansicht listet
   die von galgal gelöschten Dateien (Wiederherstellen/Endgültig löschen, „Jetzt leeren").
3. **Nextcloud-Desktop-Client erkennen:** aus `~/.config/Nextcloud/nextcloud.cfg` die Zuordnung
   lokaler Sync-Ordner ↔ Remote-Pfad lesen. Dateien darin gelten als lokal **und** Cloud (ein Eintrag,
   Fall-A-Löschdialog), ohne Upload/Download.
4. **Backup-Ordnerpaare** bleiben (lokaler Ordner → Nextcloud, Intervall, Dedup per SHA-256, Protokoll),
   laufen bei geöffneter App oder – in den Einstellungen umschaltbar – im Hintergrund per systemd-User-Timer
   (`galgal-linux --backup`, siehe 5.13).
   Akku-Modi entfallen auf dem Desktop bis auf „nur am Netzteil" (UPower), „nur WLAN" über NetworkManager.
5. **Kamera-Eintrag** → „Kamera-Ordner" (einstellbarer Ordner, z.B. Nextcloud-InstantUpload).
6. **Standard-Bildbetrachter:** `.desktop` mit `MimeType=image/*;video/*`, `galgal-linux <datei>` öffnet
   im Viewer (bekannte Datei) bzw. Einzelansicht (unbekannte).
7. **Kindermodus:** Vollbild-Kiosk ohne Aktionen/Menü, Verlassen nur per Tastenkombination + Bestätigung
   (kein Screen-Pinning auf dem Desktop).
8. **Gesten → Maus/Tastatur:** Pinch-Spalten → Strg+Mausrad/Strg+±; Swipe → Pfeiltasten/Mausrad;
   Doppeltipp-Zoom → Doppelklick; Langdruck-Auswahl → Strg/Shift-Klick + Rahmenauswahl; Langdruck-Vorschau
   → Leertaste. Kontextmenüs (Rechtsklick) überall. Drag & Drop aus der Galerie nach Dolphin/E-Mail.
9. **Teilen:** KDE Purpose (Share-Menü) statt Android-Share; Metadaten-Warnung bleibt.
10. **Easter Eggs:** Glücksrad (Dreifachklick auf Titel) und Tagesfilm (Doppelklick auf Datumsüberschrift)
    übernehmen; „Schüttelhaufen" → Konami-Code.
11. **Bildbearbeitung am PC größer:** Editor arbeitet in voller Auflösung (statt max. 3000 px), mit
    Rückgängig/Wiederholen.
12. **Layout:** Seitenleiste dauerhaft sichtbar (Kirigami GlobalDrawer, auf breitem Fenster angeheftet),
    Detailansicht als rechtes Seitenpanel neben dem Viewer statt Bottom-Sheet.

13. **Hintergrunddienste (Nutzerentscheidung):** in den Einstellungen getrennt schaltbar
    - „Backup im Hintergrund" → systemd-User-Timer + Service `galgal-linux-backup` (Intervall aus den
      Backup-Einstellungen).
    - „Bildanalyse im Hintergrund" → systemd-User-Timer + Service `galgal-linux-analyze`
      (`galgal-linux --analyze`, headless) mit `CPUQuota=100%` (max. 1 Kern), `Nice=19`,
      `IOSchedulingClass=idle`; Analyse-Threads im Prozess auf 1 begrenzt (OpenCV/Tesseract-Threads = 1).
    - Die App schreibt die Units nach `~/.config/systemd/user/` und aktiviert/deaktiviert sie per
      `systemctl --user`; Status (zuletzt gelaufen, Fehler) wird in den Einstellungen angezeigt.
    - Läuft die App selbst, übernimmt sie die Arbeit nicht doppelt (Sperrdatei, SQLite-WAL für parallelen
      Zugriff).

## 6. Funktionsumfang (aus der Handy-App, Stand Commit e133084)

Jeder Punkt ist ein Abnahmekriterium. Details zu Verhalten: Inventar der Handy-App in diesem Repo
unter `docs/handy-feature-inventory.md`.

- **Navigation:** Seitenleiste Galerie, Kamera-Ordner, Favoriten, Alben, Karte, Ordner, Ordnerbaum,
  Personen, Tags, Online-Ordner, Videos, Papierkorb, Kindermodus (optional), Protokoll; unten Duplikate,
  Backup, Einstellungen. Theme System/Hell/Dunkel. Sprachen EN+DE (ki18n).
- **Galerie-Raster:** gemischte lokale + Cloud-Zeilen, Badges (Video, nur Cloud, lokal+gesichert),
  Spaltenzoom app-weit, Datums-/Buchstaben-Abschnitte ein-/ausklappbar, Zeitsprung-Scrollleiste
  (Jahr/Monat, optional logarithmisch), Sortierungen Smart/EXIF/Datei-Erstellt/Datei-Geändert/Name,
  Ordnerfilter, Aktualisieren (F5), Warnung bei veraltetem Sync, Mehrfachauswahl mit Teilen/Album/
  Lokal speichern/Löschen/GPS setzen, Vorschau während Auswahl, Thumbnail-Vorladen in Scrollrichtung,
  animierte GIF/WebP.
- **Viewer:** Blättern über Fotos und Videos, Zoom/Pan, Doppelklick-Zoom, Favorit, Löschen (Fälle A/B/C),
  Drehen verlustfrei (EXIF; Cloud: Download/Upload mit `X-OC-MTime`), Details, Bearbeiten, Teilen,
  Album, Lokal speichern, „In Galerie zeigen", Papierkorb-Modus, Pfadanzeige, Vollbild (F11).
- **Details:** einklappbare Abschnitte Speicherort (beide Pfade), Tags (Chips mit Farbe/Konfidenz,
  Hinzufügen mit `;`+Autovervollständigung, Umbenennen/Zusammenführen, Farbe, Entfernen), Gesichter,
  Ort (Minikarte, Ort setzen per Kartenauswahl), OCR (kopierbar), EXIF (kuratiert + alle; Cloud per Range).
- **Video:** Videos-Raster, Player mit Zoom/Pan, ±5 s, 2×-Geschwindigkeit, Cloud-Streaming mit Auth,
  Cloud-Video-Thumbnail-Sidecar `.thumb_<video>.jpg` (lesen/erzeugen/mitlöschen), Video-Editor Trim +
  Crop mit Seitenverhältnis-Presets (lokal).
- **Editor:** Zuschneiden, Drehen, Helligkeit/Kontrast/Sättigung, Presets (Original/Warm/Kühl/Vivid/
  S-W/Sepia), Stift (Farben, Strichstärke), Verpixeln-Rechteck live, Speichern „Original ersetzen"
  (Name, Zeitstempel, Aufnahmedatum, GPS erhalten) oder „Kopie" (`_edit`), Cloud-Bilder bearbeitbar.
- **Suche:** Volltext über OCR/Tags/Personennamen, Filter Gesichter/Tags ein/aus, Datum/Datumsbereich,
  Ergebnis-Raster mit Auswahl/Sortierung.
- **Karte:** OSM, runde Thumbnail-Marker mit Bildschirm-Clustering, Klick → Raster, Zoomgrenzen,
  Ansicht bleibt beim Zurückkehren erhalten.
- **Personen:** Cluster-Raster (Gesichtsausschnitt), „Unbekannt #n", Umbenennen, Zusammenführen bei
  gleichem Namen mit Warnung, verwaiste Cluster aufräumen.
- **Tags-Ansicht:** Tag-Blasen nach Häufigkeit mit Vorschau, Raster je Tag mit Ordnerfilter und
  Mindest-Konfidenz-Regler.
- **Analyse-Pipeline:** Gesichter → Embedding → Clustering → Klassifikation → OCR, je Schritt Modell
  oder Aus; nur am Netzteil; Cloud-Ordner nur mit Ordner-ML-Schalter; Cloud-GPS lesen; Fehler pro Bild
  bricht nicht ab; Protokoll-Ansicht (Klick öffnet Bild).
- **Alben:** Kreis-Raster, Hinzufügen (zuletzt genutztes vorausgewählt, neu anlegen inline), Entfernen,
  Umbenennen, Export als Ordner oder ZIP (Cloud-Elemente temporär laden), Löschen nur Album oder mit
  Dateien; **neu:** Nextcloud-Dateiformat (4.2).
- **Ordner:** Liste/Kacheln mit Cover/Anzahl, Ordnerbaum, Ordnerausschluss (Baum mit Checkboxen),
  versteckte Ordner ausblenden.
- **Favoriten:** Raster, „aus Favoriten entfernen".
- **Papierkorb:** siehe 5.2; Viewer im Papierkorb-Modus.
- **Duplikate:** dHash 64 bit, ≤ 5 Bit Hamming, gleiches Seitenverhältnis, flache Bilder ignorieren,
  Cloud über Vorschau-API (128 px), Gruppen mit bester Kopie markiert, Pfad im Viewer.
- **Online-Ordner:** Login Flow v2, ausklappbarer WebDAV-Baum, Raster aus Listing, Viewer, Auswahl von
  Online-Ordnern für die Hauptgalerie (inkl. Unterordner, ML-Schalter je Ordner), Neu-Listing max. alle
  10 min, Zeile erst nach zwei fehlenden Listings löschen, Thumbnails dauerhaft speichern/leeren/vorladen,
  „Lokal speichern" in Download-Ordner.
- **Backup:** siehe 5.4 (Ordnerpaare, Optionen je Paar, Intervall, Protokoll, Verknüpfung lokal↔Cloud).
- **Metadaten schreiben:** Schalter Tags/Gesichter/OCR, „Jetzt schreiben" mit Bestätigung, Ergebnis-
  zähler, Zeitstempel erhalten, Teilen-Warnung; **neu:** sofortiges Schreiben manueller Tags (4.1).
- **Einstellungen:** Darstellung, Ordner, Analyse, Nextcloud, Online-Ordner, Ordnerausschluss,
  Speicher (DB-/Thumbnail-Größe), Metadaten, **neu:** Collections-Ordner, Upload-Ordner, Bibliotheksordner.
- **Easter Eggs:** siehe 5.10.

## 7. Arbeitspakete (grobe Reihenfolge)

Jedes Paket endet mit lauffähigem Build und einem oder mehreren Commits.

0. **Toolchain:** Dev-Pakete installieren (braucht `sudo` vom Nutzer): `cmake extra-cmake-modules
   qt6-base-dev qt6-declarative-dev libkf6kirigami-dev kirigami-addons-dev libkf6i18n-dev
   libkf6config-dev libkf6coreaddons-dev libkf6kio-dev libkf6purpose-dev qt6-multimedia-dev
   qt6-location-dev qtkeychain-qt6-dev libexiv2-dev libopencv-dev libtesseract-dev tesseract-ocr-deu
   kimageformat6-plugins ffmpeg` (genaue Namen bei der Installation prüfen).
1. **Gerüst:** CMake/ECM-Projekt, Kirigami-App mit Seitenleiste, Einstellungen (KConfig), `.desktop`,
   Icon, ki18n, Tests (QtTest), README/PROGRESS.md.
2. **Index & Galerie:** SQLite-Schema, Bibliotheks-Scanner + KDirWatch, Thumbnail-Cache, Raster mit
   Abschnitten, Sortierung, Spaltenzoom, Scrollleiste, Auswahl.
3. **Viewer & Details:** Viewer, Drehen, Favoriten, EXIF-Details, Papierkorb (KIO), Löschdialoge.
4. **Tags (manuell) + XMP-Format 4.1:** Tag-UI, Tags-Ansicht, Lesen/Schreiben mit exiv2 (inkl. MWG-Lesen),
   mtime-Erhalt, Schreibwarteschlange.
5. **Editor.**
6. **Ordner, Ordnerbaum, Ausschluss, Favoriten, Kamera-Ordner.**
7. **Nextcloud:** Login Flow v2, KWallet, WebDAV-Client, Online-Ordner-Baum, Cloud-Zeilen in Galerie,
   Cloud-Thumbnails, Nextcloud-Desktop-Client-Erkennung, Cloud-Drehen/Löschen/Lokal speichern.
8. **Alben + Format 4.2:** lokal, dann Nextcloud-Dateien mit Merge/ETag, Warn-/Upload-Dialog, Export.
9. **Video:** Player, Videos-Ansicht, Cloud-Streaming, Sidecar-Thumbnails, Video-Editor (ffmpeg).
10. **Analyse-Pipeline:** Modelle (YuNet, SFace, EfficientNet-Lite, Tesseract), Personen, Auto-Tags,
    OCR, Protokoll, Metadaten-„Jetzt schreiben".
11. **Suche (FTS5) und Karte (QtLocation, Clustering, GPS setzen).**
12. **Duplikate, Backup-Ordnerpaare, Teilen (Purpose), Kindermodus, Standard-Viewer, Easter Eggs.**
13. **Handy-App umbauen** (Tags lesen, `dc:subject` schreiben, Alben-Dateien) – im Repo `../galgal`.
14. **TV-App umbauen** (Alben lesen) – im Repo `../galgal-tv`.
15. **Politur:** Performance mit großer Bibliothek (100k), Tastenkürzel-Übersicht, Übersetzung DE.

## 8. Dem Bauenden überlassen

Interne Klassenstruktur, QML-Komponentenaufteilung, DB-Schema-Details, Wahl konkreter ONNX-Modellvarianten
und Schwellenwerte (Startwerte von der Handy-App übernehmen), Thumbnail-Größen, Threading-Details.

## 9. Meine Entscheidungen zum Gegenlesen

- ML-Tags nur im galgal-Namespace; Datei ist Wahrheit für manuelle Tags; immer XMP-Merge statt Ersetzen.
- Keine Sidecar-Dateien – HEIC/Video-Tags bleiben in der DB.
- Massen-/Cloud-Schreibvorgänge über persistente Warteschlange.
- Album-Grabsteine statt Datei löschen; keine lokalen Pfade in Album-Dateien.
- TV liest Alben über eine eigene Freigabe von `galgal-collections/` (`collections:` in der YAML).

- Stack C++/Qt6/Kirigami (statt Python oder Compose Desktop).
- Tags zusätzlich in `dc:subject`; manuelle Tags am PC sofort in die Datei, ML-Ergebnisse nur per Knopf.
- Album-Datei `*.galgal.json` mit Tombstones + ETag-Merge; Upload-Ziel `galgal-uploads/<Album>/`.
- TV zeigt Alben nur, soweit Freigaben die Bilder abdecken.
- Album-Pfade relativ zur Album-Datei + Selbstheilung über Name/Größe/Datum.
- Nextcloud-Desktop-Client-Ordner werden als „lokal + Cloud" behandelt.
