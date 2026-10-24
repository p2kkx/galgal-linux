# PROGRESS

## Stand
Meilenstein 1 (`docs/superpowers/plans/2026-10-24-m1-gallery-viewer.md`): Task 0 und 1 erledigt, weiter mit Task 2.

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
(folgen in Task 6/9)
