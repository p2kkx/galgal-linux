# galgal-linux – Hinweise für Claude

KDE-Desktop-Version der Android-App `../galgal` (C++20/Qt6/Kirigami). Kommunikation mit dem Nutzer auf Deutsch.

## Zuerst lesen
1. `PROGRESS.md` (sobald vorhanden) – Stand, bindende Entscheidungen, wo weitermachen.
2. Aktueller Meilenstein-Plan unter `docs/superpowers/plans/` – Tasks der Reihe nach abarbeiten,
   Checkboxen (`- [ ]` → `- [x]`) im Plan beim Erledigen abhaken und mitcommitten.
3. Bei Fragen zum Verhalten: `docs/superpowers/specs/2026-10-24-galgal-linux-design.md`, dann
   `docs/handy-feature-inventory.md`, dann der Kotlin-Code in `../galgal` (Werte/Schwellen von dort übernehmen).

## Arbeitsweise (vom Nutzer festgelegt)
- Ausführung "Native" mit dem Skill `superpowers:executing-plans`: alle Tasks selbst umsetzen, TDD
  wie im Plan (Test zuerst, FAIL sehen, implementieren, PASS), nach **jedem** Task committen.
  Am Ende eines Meilensteins einen frischen Reviewer-Agenten über den ganzen Meilenstein schicken,
  Befunde beheben, dann den Plan für den nächsten Meilenstein schreiben (`superpowers:writing-plans`,
  Roadmap-Tabelle am Ende des M1-Plans) und dem Nutzer zur Durchsicht geben.
- Regelmäßige, kleine Commits auf `master`, Nachrichten auf Englisch. Git-Identität ist im Repo gesetzt
  (`Alex <alex.lange@posteo.de>`), nicht ändern. Das Remote ist `github.com/p2kkx/galgal-linux` (Standardzweig `main`).
- Entscheidungen, die nicht im Plan/Spec stehen und das Ergebnis für den Nutzer ändern: fragen.
  Kleine technische Entscheidungen selbst treffen und in `PROGRESS.md` unter "Entscheidungen" notieren.
- Abweichungen vom Plan (z.B. API existiert in KF6 6.13 anders) nicht stillschweigend: kurz im Plan
  am Task vermerken und in der Commit-Nachricht erwähnen.

## Umgebung
- Debian 13, Plasma 6.3, Qt 6.8, KF6 6.13. Systemsprache Deutsch → für parsebare Ausgaben `LANG=C` setzen
  (z.B. `LANG=C apt-cache policy …`).
- Pakete installiert der Nutzer selbst: `! sudo bash scripts/setup-toolchain.sh`. Fehlt ein Paket,
  Skript ergänzen und den Nutzer bitten, es erneut auszuführen – nie selbst `sudo` versuchen.
- Bauen: `cmake -B build -G Ninja && cmake --build build`; Tests: `ctest --test-dir build --output-on-failure`.
  Kein `rm -rf build` ohne Grund (inkrementell bauen).
- GUI kann gestartet werden (`./build/bin/galgal-linux`), es läuft eine echte Plasma-Sitzung; für
  Sichtprüfung Screenshot per `spectacle -b -n -a -o <scratchpad>/shot.png` und Bild ansehen.
- Tests dürfen nie die echte Bibliothek, den echten Papierkorb oder `~/.config` anfassen:
  `QStandardPaths::setTestModeEnabled(true)` und Temp-Verzeichnisse / `XDG_DATA_HOME` umbiegen.
- Nutzerdaten (`~/Bilder`, Nextcloud) nur lesend verwenden, bis Löschen/Drehen per Tests abgesichert ist.
