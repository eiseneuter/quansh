# Quansh – C++/SDL3-Fassung

Eine gemeinsame Codebasis für Linux und Windows. Sie ersetzt die beiden pygame-Fassungen
(`../linux/quansh_game.py`, `../windows/quansh_game.py`), die unverändert liegen bleiben;
eine Sicherung beider liegt unter `Quansh/backup/python-original-2026-11-13/`.

## Bauen

```bash
./build.sh linux      # schneller nativer Build zum Entwickeln -> build/linux/dist/Quansh
./build.sh appimage   # Linux-AppImage im Docker-Container     -> dist/Quansh-x86_64.AppImage
./build.sh windows    # Windows-EXE (64 Bit) als ZIP           -> dist/Quansh-windows-x86_64.zip
./build.sh all        # appimage + windows
./build.sh test       # Selbsttest, Fuzz und Tutorial-Durchlauf ohne Fenster
```

- **AppImage:** wird in `ubuntu:20.04` gebaut (glibc 2.31) und läuft dadurch auch auf älteren
  Distributionen (Ubuntu 20.04+, Debian 11+, Fedora 32+ …). Eingebettet wird die statisch gelinkte
  AppImage-Runtime – das Zielsystem braucht kein FUSE. Voraussetzung zum Bauen: Docker.
  `appimagetool` und die Runtime liegen in `packaging/linux/cache/` und werden nur geladen, wenn sie fehlen.
- **Windows:** Cross-Build mit [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) unter
  `toolchains/llvm-mingw` (derzeit ein Verweis auf die Toolchain im ZLIMESTORM-Projekt; alternativ
  `LLVM_MINGW_ROOT=/pfad ./build.sh windows`). Die EXE ist vollständig statisch gelinkt und braucht
  keine DLLs, nur den Ordner `assets/` daneben.
- SDL3, SDL3_image, SDL3_ttf (mit FreeType + HarfBuzz) und SDL3_mixer werden aus `third_party/`
  statisch mitgebaut; auf dem Zielsystem muss nichts installiert sein.

## Bedienung (neu gegenüber der Python-Fassung)

- Das Fenster ist frei skalierbar; die Spielfläche wird in jeder Größe scharf neu gezeichnet
  (keine hochskalierte Bitmap) und der Hintergrund füllt immer das ganze Fenster.
- Vollbild: Knopf oben links, **F11** oder **Alt+Enter**; **Esc** verlässt das Vollbild.
  Es ist randloses Vollbild in der Desktop-Auflösung des Bildschirms, auf dem das Fenster liegt.
- Lautstärke, Sprache und Vollbild werden gemerkt (`settings.ini` im Benutzerordner).
- Startparameter: `--windowed`, `--fullscreen`, `--debug-ai` (KI-Bewertung einblenden).

## Aufbau

| Datei | Inhalt |
|---|---|
| `src/core.*` | Brett, Regeln, KI, Schnelldurchlauf – kein SDL |
| `src/game.*` | Spielablauf (Zustandsautomat), Eingabe, Undo, KI-Thread |
| `src/tutorial.cpp` | Tutorial (17 Schritte) |
| `src/draw.cpp`, `src/gfx.*` | Darstellung; auflösungsunabhängige Zeichenschicht |
| `src/audio.*` | Musik-Playlist |
| `src/main.cpp` | Fenster, Hauptschleife, Testmodi |
| `tests/` | KI-Vergleichstest gegen das Python-Original, Tutorial-Skript |

Die Logik läuft in festen 60-Hz-Schritten (wie die 60 fps des Originals), unabhängig von der
Bildwiederholrate. Die KI rechnet in einem eigenen Thread auf einer **Kopie** des Spielstands;
das Original ließ den Thread auf dem echten Brett probeziehen, während dieses gezeichnet und
angeklickt wurde.

## KI: gleiche Regeln, nur schneller

Die Bewertungsregeln (Punkte, Malusse, Taktiken Chaos/Front/LOS/Edge/Harass, Offensiv/Defensiv)
sind 1:1 übertragen. Schneller wird die KI allein durch die Datenstrukturen (feste Arrays,
vorberechnete Nachbarn, Fünferfenster und Abstände, keine doppelten Formationsberechnungen).

Nachweis: `tests/ai_diff.py` spielt mit dem unveränderten `quansh_game.py` Partien, fragt vor
jedem Zug die Original-KI und schreibt Stellung und Antwort heraus; `aitest` rechnet sie in C++ nach.

```bash
cmake --build build/linux --target aitest
gunzip -c tests/ai_reference.txt.gz > /tmp/ref.txt && build/linux/aitest /tmp/ref.txt
# neue Stellungen erzeugen (dauert, die Python-KI braucht ~1,5 s je Stellung):
python3 tests/ai_diff.py ../linux /tmp/pos.txt 12 1 && build/linux/aitest /tmp/pos.txt
```

Stand: 2 885 Stellungen (Setz- und Zugphase, 2–4 Spieler, alle Taktiken) – 0 Abweichungen in Zug,
Score, Malus und Edge-Zustand. Rechenzeit je Stellung ~1,5 s (Python) gegenüber ~3,5 ms (C++).

**Auffälligkeit, bewusst NICHT geändert:** Mehrere Regeln prüfen „benachbart" mit
`Abstand < GRID_SCALE * 1.5` (= 90 px). Benachbarte Knoten liegen aber ~104 px auseinander, die
Bedingung trifft also nur auf denselben Knoten zu. Betroffen: Front-Taktik (Bonus fürs Anlegen an
Freunde, Phalanx), Anti-Klumpen-Malus (Dreiecke), „Freunde zu nah"-Malus, Zwischenschritt-Bonus neben
3er-/4er-Reihen und das Heranrücken an 4er-Reihen. Diese Regeln greifen im Original praktisch nie;
der Port bildet das exakt so nach. Mit `GRID_SCALE * 1.8` würden sie aktiv – das verändert aber die
Spielweise der KI und sollte bewusst entschieden werden.

## Abweichungen vom Original (Fehlerbehebungen)

- **Schnelldurchlauf („AI Battle" aus):** läuft im Hintergrund statt das Fenster einzufrieren.
  In der Setzphase gestartet setzte das Original bis zum Abbruch nur Ringe (es schaltete nie in die
  Zugphase); behoben. Außerdem gab dort bei einer fremden Fünferreihe der Spieler am Zug seinen Ring
  ab statt des Reihenbesitzers; behoben.
- **Eingeschlossene Spieler:** Wer keinen Ring mehr bewegen kann, setzt aus (das Original blieb
  hängen). Kann niemand mehr ziehen, endet die Partie; Reihenfolge nach entfernten Ringen.
- **Klicks auf Bedienelemente** (Optionen, Sprache, Lautstärke) lösen nicht mehr zusätzlich einen
  Brettklick aus (z. B. ungewolltes Würfeln).
- **Neues Spiel:** eine alte Ringauswahl aus der vorigen Partie wird verworfen.
- **Spielende:** nach dem letzten Ring läuft keine „Geisterpartie" mehr weiter.
- **Undo** stellt den kompletten Stand als Kopie wieder her (auch das KI-Gedächtnis).
- **Tutorial:** siehe Kopfkommentar in `src/tutorial.cpp`.
- Ringe der obersten/untersten Knoten werden nicht mehr vom Fensterrand abgeschnitten
  (Spielfläche hat oben und unten 20 px Luft).

Unverändert übernommen (Regelwerk des Programms): Nach „Gold" wird nicht erneut gewürfelt, sondern
der nächste Spieler ist dran; der Steinvorrat ist unbegrenzt.

## Tests ohne Fenster

```bash
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy
build/linux/dist/Quansh --selftest 10 --seed 1   # komplette KI-Partien, animiert + Schnelldurchlauf
build/linux/dist/Quansh --fuzz 2000 --seed 1     # zufällige Klicks durch Menü, Spiel und Tutorial
build/linux/dist/Quansh --script "click 1000 850; until MOVEMENT 5000; shot /tmp/a.png; print; quit"
```

Skriptbefehle (durch `;` getrennt, Koordinaten logisch 1920×1000): `wait N` (Logikschritte),
`click x y`, `node q r` (Klick auf Brettknoten), `move x y`, `text abc`, `shot datei.png`,
`size w h`, `fullscreen`, `lang 0|1`, `mode i AI|Hum|Non`, `opt ai|mark|auto|debug 0|1`,
`until ZUSTAND maxSchritte`, `print`, `quit`. Im Skriptmodus rechnet die KI synchron, der Ablauf
ist mit `--seed N` reproduzierbar.

Entwicklungs-Build mit ASan/UBSan: `cmake -S . -B build/asan -G Ninja -DQ_SANITIZE=ON`.
