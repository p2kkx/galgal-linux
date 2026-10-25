# PROGRESS

## Stand
Meilenstein 5 (Duplikate, Backup, Teilen, Standard-Viewer, Kindermodus, Easter Eggs, 100k-Budgets, UI-Politur) umgesetzt, Tasks 0–10 committet, 60/60 Tests grün, Voll-Build `-j1` ohne eigene Warnungen (nur alte Test-Warnungen). Review M5 behoben (siehe unten). Als Nächstes: M6 (Handy-App) laut Roadmap. Plan M5: `docs/superpowers/plans/2026-10-25-m5-duplicates-backup-share-kids-polish.md`.

## Bindende Entscheidungen
- Siehe Spec §9 und `CLAUDE.md`. Commits direkt auf `master`, kein Push.

## Entscheidungen (technisch, selbst getroffen)
- Settings: KConfigXT-Klasse `Settings` (Singleton), per `qmlRegisterSingletonInstance` als `org.galgal.linux.Settings` in QML.
- Theme-Umschaltung in `main.cpp` über `QStyleHints::setColorScheme` bei `themeModeChanged`.
- QML-Modul `org.galgal.linux` via `ecm_add_qml_module`, Start per `loadFromModule`.

## Offene Punkte
- Beim Start erscheint `Main.qml:60: QML Page: Created graphical object was not placed in the graphics scene.` (rein kosmetisch, Seite wird angezeigt).
- `ctest` listet nur `appstreamtest` (ECM), eigene Tests kommen ab Task 2.

## Zeiten
- Start mit vorhandenem Index (2500 synthetische JPEGs): Prozessstart → erstes Raster ≈ 0,64 s (Task 6, Ziel < 1 s).
- Erst-Scan (2500 kleine synthetische JPEGs, frische DB): alle Zeilen nach ≈ 1,6 s (Task 9). Echte Bibliothek `~/Bilder` enthält nur 1 Datei, daher keine Messung dort.

## Hinweise Task 3
- `scanFolder` scannt rekursiv (neue Unterordner werden so mit erfasst). `LibraryWatcher` ist noch nicht per Test abgedeckt, wird in Task 6 manuell geprüft.
- Unlesbare Dateien zählen als `failed` und werden nicht indexiert; kaputte, aber lesbare Bilder (0 Byte) werden ohne Metadaten indexiert (Thumbnail-Platzhalter in Task 4).
- `galgalcore` wird mit `-fexceptions` gebaut (exiv2 wirft), KDE-Default ist `-fno-exceptions`.

## Hinweise Task 6
- Raster = `ListView` über `GridRowsModel` (Kopfzeilen + Kachelzeilen); Kacheln einer Zeile über `MediaRangeModel` (Ausschnitt des flachen `MediaGridModel`). So bleibt alles virtualisiert, auch bei tausenden Bildern pro Monat.
- Manuell geprüft (Screenshot, synthetische Bibliothek in einem isolierten XDG-Profil): Raster, Spaltenzoom (per Code ausgelöst), Abschnitt einklappen, Sortierwechsel auf Name, Sprungleiste mit Jahren/Monaten.
- NICHT interaktiv geprüft (kein xdotool/ydotool vorhanden): Strg+Mausrad, Rahmenauswahl per Mausziehen, Klick/Ziehen auf der Sprungleiste, Shift/Strg-Klick, Leertaste. Beim Nutzertest besonders ansehen; Rahmenauswahl konkurriert evtl. mit dem Flick-Verhalten der ListView.
- Klick auf eine Kachel ohne Auswahl sendet `openMedia(model, gridRow)` aus `GalleryPage`; der Viewer hängt in Task 7 an.

## Hinweise Task 7
- Orientierung kommt überall aus dem Index (EXIF, bei PNG/WebP XMP `tiff:Orientation`) und wird selbst angewendet (`ImageTransform`), nicht per Qt-AutoTransform (das ignoriert XMP). Thumbnail-Schlüssel enthält die Orientierung, Kachel-URL trägt `?o=<orientation>`.
- Viewer-Bilder über `image://viewer/<id>?o=…` (aufrecht, auf Fenstergröße skaliert; beim Zoomen > 1,05 wird die Vollauflösung darübergelegt). GIF/WebP laufen als `AnimatedImage` direkt von der Datei. Videos zeigen nur das Thumbnail.
- `pageStack` läuft im Einspalten-Modus, damit der Viewer die ganze Fläche nimmt.
- Manuell geprüft: Viewer öffnen, Details-Panel, Drehen (Orientierung in Datei geändert, mtime erhalten). Nicht interaktiv geprüft: Strg+Mausrad-/Pinch-Zoom, Doppelklick-Zoom, Pan-Grenzen, Pfeiltasten, F11 (kein Eingabewerkzeug).
- Löschen-Aktion im Viewer ist bis Task 8 deaktiviert.

## Hinweise Task 8
- `TrashService` (KIO) in `core/`, Fassade in `GalleryController`. Trash-Tests laufen unterhalb des Build-Verzeichnisses (gleiches Device wie `$XDG_DATA_HOME`), der echte Papierkorb bleibt unberührt. `tst_trashunavailable` ist ein eigener Prozess, weil kio_trash den Papierkorbpfad pro Worker cached.
- Abweichungen siehe Hinweis im Plan vor Task 9 (Leeren nur eigene Einträge, Vorschau statt Viewer-Modus, Favoriten-Flag geht beim Wiederherstellen verloren).
- Viewer: Löschen blendet das Bild sofort aus (nächstes Bild), doppeltes Löschen derselben Datei wird ignoriert.
- Nicht interaktiv geprüft: Löschen/Wiederherstellen per UI, Bestätigungsdialoge (nur Trash-Seite leer gerendert).

## Hinweise Task 9
- Sauberer Voll-Build ohne Warnungen aus eigenem Code (nur das Qt-Paket-Rauschen `-Wmissing-include-dirs`), 11/11 Tests grün.
- Deutsch: `po/galgal-linux.pot` und `po/de/galgal-linux.po` (70 Meldungen), installiert über `ki18n_install(po)`. Neue Strings später mit `xgettext` (Keywords `-kde -ki18n:1 -ki18nc:1c,2 -ki18np:1,2 -ki18ncp:1c,2,3`) neu extrahieren.
- WICHTIG beim Bauen: nie parallel mit allen Kernen kompilieren (Rechner hat 8 GB, die Session wurde zweimal wegen Speichermangel beendet). `cmake --build build -j2`, Voll-Rebuilds `-j1` im Hintergrund.
- Offene Punkte für den Nutzer: interaktive Bedienung (Maus/Tastatur, Rahmenauswahl, Zoom im Viewer, Löschen/Wiederherstellen per UI) wurde mangels Eingabewerkzeug nicht getestet.

## Review-Befunde M1 (frischer Reviewer, Opus) – behoben
- Kritisch: DB-Verbindungen waren nach Thread-ID benannt; glibc recycelt IDs → leere Galerie/Thumbnails nach Pausen. Jetzt eindeutiger Name pro Thread, Aufräumen beim Thread-Ende (`tst_database::connectionSurvivesThreadIdReuse`).
- Scanner hält keine lange Schreibtransaktion mehr während Metadaten gelesen werden (Favoriten/Drehen/Papierkorb wurden bis 5 s blockiert und scheiterten still).
- Unlesbare Ordner und leere Wurzeln (nicht eingehängtes Laufwerk) löschen keine Index-Zeilen/Favoriten mehr; entfernte Wurzeln werden bereinigt (nur wenn alle konfigurierten Wurzeln erreichbar sind); `scanFolder` akzeptiert nur Ordner unterhalb einer Wurzel; Watcher ignoriert Pfade außerhalb/an gelöschten Wurzeln; `rescan()` während eines Scans wird vorgemerkt statt verworfen.
- Papierkorb: Einträge werden vor Löschen/Wiederherstellen/Abgleich gegen die `.trashinfo` (Pfad + Löschzeit) geprüft, damit kio_trash-Namenswiederverwendung keine fremden Dateien trifft; kein Thumbnail-Decoding mehr im UI-Thread beim Löschen; Wiederherstellen scannt asynchron; Papierkorb-Thumbnails fallen auf die Datei zurück.
- Veraltete Bilder durch wiederverwendete SQLite-IDs: Bild-URLs tragen mtime/Löschzeit.
- Kleinere Punkte: Viewer-Löschsperre wird nach `trashFinished` zurückgesetzt; `GalleryController` gehört der QApplication (Shutdown-Reihenfolge).

### Zurückgestellt (Minor, bewusst nicht behoben)
- Drehen eines JPEG mit Orientierung nur in XMP startet bei EXIF 1 (Sprung um 180°).
- Drehen schreibt JPEG in place; bei vollem Datenträger kann die Datei abgeschnitten werden (Backup/Platzprüfung wäre nötig).
- Jeder KIO-Fehler außer „nicht vorhanden"/„abgebrochen" führt zur Rückfrage „Endgültig löschen?" (auch vorübergehende).
- Zweite Rückfrage überschreibt die IDs eines noch offenen Dialogs.
- Symlinks auf Dateien werden zusätzlich zum Ziel indexiert.
- Papierkorb vorschau ignoriert XMP-Orientierung; `details()` blockiert den UI-Thread; Viewer-Vorladen nutzt abweichende URL; `MediaRangeModel::setFirst` ohne Zeilen-Signale.
- Tests: `unreadableAndVanishingFiles` lässt keine Datei mitten im Scan verschwinden.

## Hinweise M2 Task 8 (Editor-Oberfläche)
- Sichtprüfung per Screenshot (temporäres Startargument, nicht eingecheckt): Editor lädt, Vorschau, Leisten für Anpassen, Zuschneiden (Overlay mit Ecken, Drittel-Gitter) und Stift sichtbar korrekt. Layout-Fehler gefunden und behoben (Zuschneiden-Leiste war breiter als die Seite → jetzt `Flow`).
- NICHT interaktiv geprüft (kein Eingabewerkzeug): Ziehen der Zuschneide-Ecken, Stift-Strich, Verpixeln-Ziehen mit Live-Vorschau, Schieberegler (eine Undo-Stufe je Ziehen, per Test `sliderDragCommitsOneUndoStep` abgedeckt), Speichern-Dialog, Verwerfen-Rückfrage, Strg+Z, Strg+E im Viewer.
- Beim Ziehen im Verpixeln-Werkzeug wird pro Mausbewegung synchron neu gerendert; bei sehr großen Bildern evtl. ruckelig (Vorschau ist auf Fenstergröße begrenzt, aber der Zuschnitt wird je Aufruf aus dem Volllast-Bild kopiert).

## Hinweise M2 Task 9/10 (Ordner)
- Ausschluss blendet nur aus: `MediaFilter.excludedFolders` (Liste, Ordnerliste), Scanner betritt ausgeschlossene Ordner nicht und löscht ihre Zeilen nicht (Test `exclusionHidesButKeepsRows`, per Mutation geprüft). `FolderTreeModel` speichert nur oberste Pfade; Wiedereinschließen eines Unterordners unter ausgeschlossenem Elternordner schließt dessen Geschwister aus.
- Kamera-Ordner: Setting `cameraFolder`; leer → `main.cpp` setzt nach jedem Index-Update den DCIM-/Camera-Ordner mit den meisten Medien.
- Sichtprüfung per Screenshot (temporäres Startargument, nicht eingecheckt): Ordnerkacheln mit Cover, Ordnerbaum mit Häkchen/Zahlen. Dabei Fehler gefunden und behoben: Platzhalter wurde trotz Inhalt angezeigt (nicht-reaktiver `rowCount()`).
- NICHT interaktiv geprüft: Häkchen im Baum klicken (Ausschließen/Einschließen, Teilzustand), Listenansicht-Umschalter, Klick auf Ordner → gefilterte Galerie + Chip, Kamera-Ordner-Seite, „In Galerie zeigen“ (Strg+G; Scrollen/Auswählen), Ordnerdialog in den Einstellungen.

## Zeiten M2 (synthetisch, 2500 winzige JPEGs, `-O1`)
- Erst-Scan mit XMP-Lesen: ≈ 1,2 s (M1 ohne XMP: 1,6 s – anderes Setup, gleiche Größenordnung).
- 500 Tag-Schreibvorgänge über die Queue (`processDue`): ≈ 0,13 s; Neu-Scan der 500 geänderten Dateien ≈ 0,4 s; unveränderter Neu-Scan ≈ 0,06 s. Echte Fotos (MBs, Maker Notes) sind langsamer.

## Hinweise M2 Abschluss
- Voll-Build `-j1` ohne Warnungen aus eigenem Code (nur `-Wmissing-field-initializers` in `tst_scanner.cpp` aus M1 und Qt-Paketrauschen). `po/` neu extrahiert (C++ als C++, QML als JavaScript), 158 Meldungen, `msgfmt -c` ok.
- Gesamt nicht interaktiv geprüft (kein Eingabewerkzeug): siehe die Hinweise zu Task 4, 5, 8, 9/10. Beim Nutzertest besonders: Tag-Eingabe/Chips, Tags-Seite (Rechtsklick-Menü), Editor (Ziehen, Stift, Verpixeln, Speichern-Dialog), Ordnerbaum-Häkchen.

## Review M2 (frischer Reviewer, Opus) – behoben
- Kritisch: (C1) Tags nur in der DB gingen beim Scan verloren, wenn „Tags in Dateien schreiben“ aus war → `ScanOptions.writeTagsToFiles`, dann werden Datei-Tags nur hinzugefügt. (C2) Lost Update in der Schreibwarteschlange → Spalte `generation` (Migration v3), Worker löscht/aktualisiert nur bei gleicher Generation.
- Wichtig: (I1) Lesefehler zählte als „keine Tags“ → `XmpTagData::ok`, Scanner überspringt. (I2) entfernte/umbenannte AUTO-Tags kamen aus der Datei zurück → `writeManual(…, keepAuto)` aus der DB. (I3) Unterordner unter ausgeschlossenem Elternordner lassen sich nicht einzeln einschließen (`locked`), sonst würden dessen eigene Dateien sichtbar. (I4) XMP-Schreiben jetzt atomar über Kopie + `rename` (Ordner muss beschreibbar sein, sonst `ReadOnly`). (I5) Zuschneide-Rahmen folgt `stateChanged` (Drehen/Undo). (I6) Worker prüft den Stopp zwischen den Dateien. (I7) Kachel-Stempel in `sameList`, damit „Original ersetzen“ im Raster ankommt.
- Zurückgestellt (Minor, bewusst): siehe Ledger-Liste M1–M19 – u.a. Umlaute bei Tag-Groß/Klein (SQLite NOCASE nur ASCII), Tag-Namen die mit „type=“ beginnen, Vorschau-Leistung bei 24-MP-Bildern, Tastenkürzel verdeckter Seiten (Strg+G/Strg+E im Editor – beim Nutzertest prüfen!), „Als Kopie speichern“ zeigt weiter das Original, Statusleiste der Queue nur nach vollem Durchlauf.

## Hinweise M3 Task 0–7 (Nextcloud)
- Alles gegen `FakeNextcloud` getestet (`tests/FakeNextcloud.*`, läuft im Event-Loop des Tests; blockierende Clients drehen eine verschachtelte Schleife). Für Sichtprüfungen: `build/bin/fakenextcloud_server` (Nutzer `alice`, Passwort `secret`, Ordner `/Photos/Holiday`, `/Photos/Family`). Nie gegen das echte Nextcloud getestet.
- Sichtprüfung per Screenshot (temporäre Debug-Variablen für Passwort/Ordnerwahl, nicht eingecheckt): Online-Ordner-Baum listet vom Server, Einstellungen „Nextcloud“ (verbunden), Galerie mit Cloud-Kacheln samt Thumbnails und Wolken-Badge.
- NICHT interaktiv geprüft: Login-Dialog im Browser (Login Flow v2 nur gegen Fake), Verbinden/Trennen per Klick, Häkchen im Online-Ordner-Baum, Cloud-Löschdialoge (1 = nur Cloud, 2 = lokal + Cloud), „Lokal speichern“, Drehen von Cloud-Bildern im Viewer, Download-Ordner-Dialog.
- Bekannte Lücken (bewusst, in M3-Plan notiert): Bearbeiten reiner Cloud-Bilder, Papierkorb-Ansicht kennt kein Cloud-Löschen, Details-Panel zeigt für Cloud-Bilder keine EXIF-Werte, Video-Thumbnails nur aus `.thumb_<video>.jpg`-Sidecar.
- Gefunden und behoben: der Wurzel-Aufräumschritt in `LibraryScanner::scan` hätte `nextcloud:`-Zeilen gelöscht.

## Hinweise M3 Task 8–13 (Alben)
- Format 4.2 ist in `CollectionFile`/`CollectionMerge`/`CollectionSync` umgesetzt und gegen den Fake-Server getestet (zwei Geräte = zwei Datenbankdateien, die per `Database::open` umgeschaltet werden). Entscheidung zum Gegenlesen (betrifft Handy/TV, M6/M7): `removed[].path` ist wie `items[].path` relativ zur Album-Datei (die Spec zeigt dort ein absolutes Beispiel); bei localOnly-Einträgen tragen Tombstones zusätzlich `name`/`size`/`device`. Zeitstempel in den Dateien mit Millisekunden.
- Sichtprüfung per Screenshot (temporäre Debug-Variablen, nicht eingecheckt): Albenseite mit Kreis-Covern und Anzahl, Album-Galerie mit den Mitgliedern.
- NICHT interaktiv geprüft: „Zu Album“-Dialog (Vorauswahl letztes Album, „Neu anlegen“ inline), Local-only-Dialog (Hochladen/Nur hier), Umbenennen/Löschen per Rechtsklick, „Aus Album entfernen“, Hinweisbalken „nicht verfügbar“, Sync-Status in den Einstellungen.

## Zeiten M3 (Fake-Server im selben Prozess, `-O1`)
- Listing von 2000 Dateien in 20 Ordnern in Zeilen: ≈ 1,4 s. 200 Cloud-Thumbnails (Download + Decode 1200×800 + Speichern): ≈ 0,84 s, aus dem Cache ≈ 0,07 s.
- Album-Sync mit 500 Einträgen: Erst-Push ≈ 12 ms, eine Änderung ≈ 83 ms, ohne Änderung ≈ 3 ms (ETag-Prüfung). Echte Server sind durch Latenz langsamer; gegen ein echtes Nextcloud wurde nichts gemessen oder getestet.

## Hinweise M3 Abschluss
- Voll-Build `-j1`: nur Qt-Paketrauschen (`-Wmissing-include-dirs`) und das alte `-Wmissing-field-initializers` in `tst_scanner.cpp`; Deprecation-Warnungen (`Qt::UTC`, `fromUcs4`) behoben. `po/` neu extrahiert (281 Meldungen), `msgfmt -c` ok.
- Zum Nutzertest: gegen das **echte** Nextcloud nur mit ausdrücklichem Okay (Login Flow v2 im Browser, Listing, Album-Sync, Cloud-Löschen!). Wichtig vorab: Backup des `galgal-collections`-Ordners, falls der Server schon Album-Dateien enthält.
- Bekannte Lücken M3: Bearbeiten reiner Cloud-Bilder, Cloud-Details (EXIF) im Details-Panel, Papierkorb-Ansicht für Cloud-Löschen, Browsen ungewählter Online-Ordner, Upload großer Videos liest die Datei komplett in den Speicher.

## Review M3 (frischer Reviewer, Opus) – behoben
- Kritisch: (C1) Sync-Ordner fremder Desktop-Client-Konten wurden mit dem verbundenen Konto verknüpft → `NextcloudClientConfig::forAccount`, bei Kontowechsel neu konfiguriert.
- Wichtig: (I1) Album-Einträge wurden nie neu zugeordnet, wenn Bildzeilen später entstanden/ersetzt wurden → `relinkUnmatched()` bei jedem Sync, `CloudLinker::mergeInto` zieht Albumeinträge mit. (I2) Selbstheilung erzeugte Ping-Pong → heilt nur, wenn der alte Pfad auf dem Server fehlt (404), schreibt einen Tombstone für den alten Schlüssel. (I3) doppelte IDs bei unveränderter Datei (verlorenes Löschen nach Umbenennen) → die unveränderte Eigendatei nimmt an der Auswahl teil. (I4) Zeitstempel enden wieder auf `Z`. (I5) Löschen bei gemischter Auswahl: der Umfang wird je Zeile abgebildet (lokal → lokal, nur-Cloud → Cloud, beides → beides). (I7) Trennen während Refresh räumt erst nach Ende des Refreshs auf. (I8) Viewer liest die Orientierung reiner Cloud-Bilder aus der geladenen Datei, Drehen speichert sie. (I9) Vollbild-Downloads werden nach dem Dekodieren gelöscht.
- Nutzerentscheidung offen (I6): Bei Dateien im Desktop-Sync-Ordner übertragen „Nur dieser Computer“ / „Nur Nextcloud“ die Löschung über den Sync-Client ohnehin auf die andere Seite. Annahme: drei Optionen bleiben, der Dialog erklärt es. Alternative: bei Sync-Ordner-Dateien nur „Überall löschen“.
- Zurückgestellt (Minor M1–M18, Liste im Ledger/oben): u.a. F5 aktualisiert Online-Ordner nicht, kaputte Vorgabe-URL im ZIP-Speichern-Dialog, nicht verfügbare Album-Einträge lassen sich nicht entfernen, ein fehlschlagendes GET bricht den Album-Sync ab, leerer ETag → Schreiben ohne If-Match.

## Hinweise M4 Task 0–5 (Video)
- Cloud-Videos spielen über `CloudVideoProxy` (Loopback, zufällige Token, Range, Zugangsdaten bleiben im Proxy); Sidecar-Thumbnails `.thumb_<video>.jpg` werden gelesen und bei Bedarf angelegt (abschaltbar über `CloudThumbnails::setCreateSidecars`, noch ohne Einstellungs-Schalter in der Oberfläche).
- Sichtprüfung per Screenshot (temporäre Startargumente, nicht eingecheckt): Player im Viewer mit Bedienleiste (spielt, Position 0:05/0:20), Video-Editor-Seite mit erstem Bild, Zeitleiste und Knöpfen. Der zweite Griff der Zeitleiste war beim ersten Versuch unsichtbar (Bindung) und wurde auf `sync()` umgestellt – nicht erneut per Screenshot geprüft.
- NICHT interaktiv geprüft: Abspielen/Pause per Leertaste, ±5 s, 2×, Zoom/Pan, Zuschneide-Rahmen im Video-Editor, Speichern-Dialog, Export-Fortschritt/Abbruch, Cloud-Video-Streaming gegen ein echtes Nextcloud.

## Hinweise M4 Task 6–14 (Analyse, Suche, Karte)
- Schema v6 (persons, faces, analysis_state, media_ocr, analysis_log) und v7 (`search_fts`, FTS5 `unicode61 remove_diacritics 2`). `analysis_state` hängt an `mediaStamp` (mtime*31+size), damit „Ersetzen“ im Editor neu analysiert; fehlgeschlagene Bilder werden bis zur Dateiänderung nicht erneut versucht.
- Modelle liegen NICHT im Repo: `~/.local/share/galgal-linux/models` (`scripts/fetch-models.sh`, vom Nutzer auszuführen, **nicht** ausgeführt). Ohne Modelle/Tesseract melden die Schritte „nicht verfügbar“; Tests mit echten Modellen werden übersprungen. EfficientNet-Lite gibt es nicht als ONNX im Zoo → Datei muss vom Nutzer kommen (NCHW, 224/260 px). Tesseract nutzt nur installierte Sprachen (aktuell nur `deu`; `tesseract-ocr-eng` fehlt).
- Gesichter: SFace-Cosine ≥ 0.363 (Handy: FaceNet 0.6, Embeddings nicht teilbar); Embedding-Versionen werden nie gemischt; Umbenennen auf vorhandenen Namen fragt nach Zusammenführen.
- Hintergrunddienst: systemd-User-Timer (`CPUQuota=100%`, `Nice=19`, `IOSchedulingClass=idle`), `galgal-linux --analyze` ohne Fenster (Exit 0/1/2/75 gesperrt/78 nichts verfügbar), `flock`-Sperre `analysis.lock`. Headless-Lauf analysiert keine Cloud-Bilder (kein Login ohne Fenster); Läufe im Fenster ebenfalls nur lokal (kein Download-Hook verdrahtet) – **Lücke**.
- „Jetzt schreiben“: AUTO-Tags (`galgal:Tags` mit Confidence) und Gesichtsnamen (MWG-Regionen, nie bestehende löschen) per `XmpTags::writeAuto/writeFaceNames`; OCR-Text bleibt in der DB.
- Suche: Index-Pflege per Hooks (TagController, Personen umbenennen/zusammenführen, Pipeline) + `SearchController::sync` nach Scans (Hintergrund). Suchseite = `GalleryPage` im `searchMode`.
- Karte: braucht `qt6-location-plugins` (jetzt in `setup-toolchain.sh`, Nutzer muss es ausführen) – bis dahin Platzhalter statt Karte. „Ort setzen“ per Koordinateneingabe; Datei-Schreiben (`GpsWriter`) im Hintergrund, Cloud-only-Bilder werden übersprungen.
- Messungen: Suche 10 000 Zeilen < 1 ms (Index-Aufbau 1,4 s), Kartenclustering 50 000 Punkte < 200 ms (Test), Video-Export Testvideo 11 Tests in 8 s. Pipeline-Durchsatz mit echten Modellen nicht gemessen (keine Modelle).
- NICHT interaktiv geprüft: Personen-Raster/Umbenennen-Dialog, Protokoll, Einstellungen „Analyse“, Suchleiste, Karte (Kacheln), „Ort setzen“-Dialog – nur Offscreen-Smoke ohne QML-Fehler. Protokoll-Einträge öffnen kein Bild.
- Übersetzung: 363 Meldungen, `msgfmt -c` ok.

## Hinweise M5
- Schema v8 (`media.phash`, `phash_stamp`), v9 (Backup-Tabellen), v10 (`media.external` für temporäre Zeilen geöffneter Fremddateien; `MediaFilter` blendet sie überall aus, `onlyId` zeigt genau eine).
- Duplikate: dHash 64 Bit, ≤ 5 Bit, Seitenverhältnis ±2 %, Pigeonhole mit 6 Blöcken (kein O(n²)); Seite listet nur, löscht nichts; Cloud-Bilder über 128-px-Vorschau. Lücke: keine Aktionen (Löschen/Lokal speichern) auf der Seite, `showInGallery` unverbunden.
- Backup: nur lokal → Cloud, nie überschreiben (belegter Name → „x (2).ext“, auch bei geänderter lokaler Datei), SHA-256-Dedup über alle Paare, `putFile` streamt; Dienst `galgal-linux-backup.*` (`--backup`, Exit 0/1/69/75/78), eigene Sperrdatei; Verknüpfung nur für hochgeladene, unveränderte Dateien (`CloudLinker::linkTo`). Nextcloud-Zielordner wird als Text eingegeben (kein Server-Baum).
- Teilen: KDE-Purpose-QML-Modul (`PurposeView.qml` lazy), Warnung wenn die Datei Tags/Personen/Ort enthält; Cloud-Bilder werden vorher geladen. Dialog nur per Offscreen-Smoke geprüft.
- Standard-Viewer: `.desktop` mit MimeTypes, Dateiargumente, Einzelinstanz per `QLocalServer` (`GALGAL_INSTANCE_NAME` überschreibt den Namen – Tests/Experimente erreichen nie das echte Fenster).
- Kindermodus: prozessweiter `KidsMode`-Schalter, den die Controller vor jeder Änderung prüfen (Löschen, Tags, Alben, Editor, Teilen, Karte, Backup, Analyse); Toolbar weg, Vollbild, Verlassen mit Strg+Alt+K + Bestätigung; nie persistiert.
- Easter Eggs: Glücksrad (Dreifachklick Titel), Tagesfilm (Doppelklick Datum), Konami → Schüttelhaufen; abschaltbar. Effekte nicht per Screenshot geprüft.
- 100k (Test `GALGAL_SCALE_TESTS=1`): Raster-Liste 0,6 s, Suche 1 ms / 102 ms (Präfix auf 14 000), Karte 0,13 s, Duplikatgruppen 1,6 s, Scan unverändert 0,5 s je 20 000 Dateien; Erst-Scan 20 000 Dateien 5,2 s; Suchindex-Aufbau 100k per Repositories ≈ 14 s (einmalig, im Hintergrund).
- UI: Einstellungen in Rubriken (Liste links, Karten rechts), Looks System / Modern hell / Modern dunkel (`DesignPalettes`, WCAG-Kontrast getestet), 32-px-Icons in Seitenleiste und Rubrikliste, `SettingsCatalog` bindet jede Einstellung an genau eine Rubrik. Per Offscreen-`grabToImage` geprüft (hell/dunkel Einstellungen, Galerie). **Bekannt:** Die Kirigami-Kopfleiste behält im Offscreen-Render die Desktop-Farben (heller Balken im dunklen Look) – im echten Plasma-Lauf prüfen.
- Übersetzung: 430 Meldungen, `msgfmt -c` ok.
- NICHT interaktiv geprüft: alle neuen QML-Dialoge (Backup-Paar, Teilen, Ort setzen), Kiosk-Navigation, Easter-Egg-Effekte, `qt6-location-plugins` (Nutzer muss `scripts/setup-toolchain.sh` ausführen, sonst Platzhalter statt Karte).

## Review M5 – behoben
- Kindermodus: Personen umbenennen, Backup-Paare ändern, Nextcloud trennen/Ordner wählen/drehen/löschen/lokal speichern sind jetzt gesperrt.
- Temporäre Zeilen geöffneter Fremddateien (`external = 1`) tauchen nicht mehr in Ordnerzählung, Ordnerliste, Duplikaten, Suchindex-Nachlauf und `byFolderPrefix` auf; `upsert` setzt `external=0`; `OpenFile::prepare` sucht per `byPath`.
- Backup: Abbruch bricht laufende Anfragen ab (`WebDavClient::setCancelFlag`, 100-ms-Poll), `stopOn` wertet Abbruch als `cancelled` statt „offline“; Datei, die sich während des Uploads ändert, wird nicht als erledigt verbucht (neuer Versuch beim nächsten Lauf).
- Duplikate: Cloud-Zeilen ohne Größe entscheiden nur über den Hash. Tagesfilm: ausgeschlossene und versteckte Ordner bleiben draußen. Dienst-Units: `SuccessExitStatus=75 78`. Einzelinstanz-Socket liegt in `XDG_RUNTIME_DIR`.
- Tests 60/60 grün; `tst_mapclustering` ist ein Timing-Test und kann unter `ctest -j2` einmal wackeln (einzeln grün).

## Hinweise M6 (Handy-App, Repo `../galgal`, Branch `feature/m6-xmp-tags-albums`, nicht gemergt)
- Plan: `docs/superpowers/plans/2026-10-25-m6-phone-xmp-albums.md`. Am Linux-Code wurde nichts geändert; das Handy zieht das Format aus dieser Spec nach.
- **Gegenprobe mit dem echten Linux-Code (beide Richtungen):** vom Handy-Code geschriebene Album-Dateien (inkl. Grabstein, localOnly beider Geräte, Tombstones mit Pfad und mit name/size/device) und ein JPEG mit vom Handy geschriebenem XMP wurden mit `CollectionFile::fromJson` bzw. `XmpTags::read` aus `libgalgalcore.a` gelesen – Namen, Schlüssel, manuelle Tags, AUTO-Tag mit Confidence und Gesichtsname kamen wie gedacht an. Umgekehrt sind mit `CollectionFile::toJson` erzeugte Dateien als Fixtures im Handy-Repo (`core-format/src/test/resources/collection/linux-generated*.galgal.json`) und werden verlustfrei gelesen und zurückgeschrieben.
- Festlegungen des Handys, die der PC kennen sollte: Gerätename in `localOnly.device` ist `galgal-phone@<Build.MODEL>`; Zeitstempel mit Millisekunden und `Z`; das Handy schreibt AppliedToDimensions bei neuen MWG-Regionen und nutzt dieselbe Zusammenführung wie `CollectionMerge.cpp` (portiert, gleiche Testwerte); Tombstones werden bei jedem Schreiben aus dem zusammengeführten Stand mitgeschrieben (auch die anderer Geräte).
- Das Handy liest und schreibt XMP nur bei JPEG (ExifInterface kennt für PNG/WebP keine XMP-Chunks; dort bleiben Tags in der Handy-DB) und gleicht die manuellen Tags dreifach (Datei, Datenbank, letzter gemeinsamer Stand) ab; bei einem am PC entfernten Tag wird es also auch am Handy entfernt, ein nur am Handy gesetztes Tag (noch nicht in der Datei) bleibt.
- Nutzertest nötig (nichts davon lief auf einem Gerät oder gegen ein echtes Nextcloud): Tags am Handy setzen → in der Datei/auf dem PC sichtbar; Tag am PC setzen/entfernen → am Handy; Album am Handy anlegen/umbenennen/löschen → am PC; Bild nur lokal ins Album → Hochladen-Frage; Backup-Upload eines geänderten Fotos überschreibt keine PC-Tags.

## Hinweise M7 (TV-App, Repo `../galgal-tv`, Branch `feature/m7-albums-from-collections`, nicht gemergt)
- Plan: `docs/superpowers/plans/2026-10-25-m7-tv-albums.md`. Am Linux- und Handy-Code wurde nichts geändert; die TV-App liest das Format 4.2 nur.
- Neuer YAML-Schlüssel `collections:` (Freigabelink von `galgal-collections/`, auch als Objekt mit `url`/`password`); `bravia-screensaver` liest nur bekannte Schlüssel und ignoriert ihn. Ohne den Schlüssel verhält sich die TV-App wie vorher.
- Zuordnung ohne Nutzerpfad: der Albumpfad (ohne führende `..`) wird nach dem Nextcloud-Ordnernamen einer konfigurierten Freigabe durchsucht, der Rest ist der Pfad in der Freigabe, bestätigt per Ordnerlisting (jeder Ordner einmal). Nicht auffindbare Bilder, `localOnly` und Grabsteine bleiben unsichtbar. Grenze: liegt `galgal-collections/` selbst in einem Bilderordner, verliert der relative Pfad den Namen der Freigabe und das Album bleibt leer.
- Geprüft: 43 JVM-Unit-Tests grün (Album-Datei mit den **echten** von galgal-linux und vom Handy-Code geschriebenen Dateien, Pfad-Zuordnung mit Fake-Freigaben inkl. Größenprüfung, Konfiguration, Albumauswahl), `assembleDebug` ok. Review: ein Befund (falsches Bild bei gleichem Pfad in anderer Freigabe) führte zu Größenprüfung mit Toleranz und zum Verwerfen mehrdeutiger Treffer; ein Tippfehler bei `collections:` legt nicht mehr die ganze Konfiguration lahm. NICHT geprüft: Anzeige am Fernseher, Laden gegen ein echtes Nextcloud (Freigabe von `galgal-collections/`, Passwort, `displayname` der Freigaben), Fernbedienung.
- Nutzertest nötig: öffentliche Nur-Lesen-Freigabe für `galgal-collections/` anlegen, `collections:` eintragen, am TV „Konfiguration neu laden“; Album am Handy anlegen und Bilder aus einem freigegebenen Ordner hinzufügen → erscheint am TV (nach Aktualisieren).
