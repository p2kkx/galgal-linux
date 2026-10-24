# PROGRESS

## Stand
Meilenstein 1 (`docs/superpowers/plans/2026-10-24-m1-gallery-viewer.md`): Task 0–6 erledigt, weiter mit Task 7.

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
- Erst-Scan: folgt in Task 9.

## Hinweise Task 3
- `scanFolder` scannt rekursiv (neue Unterordner werden so mit erfasst). `LibraryWatcher` ist noch nicht per Test abgedeckt, wird in Task 6 manuell geprüft.
- Unlesbare Dateien zählen als `failed` und werden nicht indexiert; kaputte, aber lesbare Bilder (0 Byte) werden ohne Metadaten indexiert (Thumbnail-Platzhalter in Task 4).
- `galgalcore` wird mit `-fexceptions` gebaut (exiv2 wirft), KDE-Default ist `-fno-exceptions`.

## Hinweise Task 6
- Raster = `ListView` über `GridRowsModel` (Kopfzeilen + Kachelzeilen); Kacheln einer Zeile über `MediaRangeModel` (Ausschnitt des flachen `MediaGridModel`). So bleibt alles virtualisiert, auch bei tausenden Bildern pro Monat.
- Manuell geprüft (Screenshot, synthetische Bibliothek in einem isolierten XDG-Profil): Raster, Spaltenzoom (per Code ausgelöst), Abschnitt einklappen, Sortierwechsel auf Name, Sprungleiste mit Jahren/Monaten.
- NICHT interaktiv geprüft (kein xdotool/ydotool vorhanden): Strg+Mausrad, Rahmenauswahl per Mausziehen, Klick/Ziehen auf der Sprungleiste, Shift/Strg-Klick, Leertaste. Beim Nutzertest besonders ansehen; Rahmenauswahl konkurriert evtl. mit dem Flick-Verhalten der ListView.
- Klick auf eine Kachel ohne Auswahl sendet `openMedia(model, gridRow)` aus `GalleryPage`; der Viewer hängt in Task 7 an.
