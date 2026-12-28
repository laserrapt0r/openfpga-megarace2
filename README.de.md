<img src="docs/platform.png" alt="MegaRace II" width="521">

# MegaRace II für den Analogue Pocket

[English](README.md) · **Deutsch**

Ein [openFPGA](https://www.analogue.co/developer)-Core, der das DOS-Spiel *MegaRace II* (Cryo Interactive / Mindscape,
1996) auf dem Analogue Pocket spielt.

Der Core führt das **unveränderte Originalprogramm** von der SD-Karte aus: Er übersetzt den x86-Code, während das Spiel
läuft, und beantwortet dessen Aufrufe an DOS, BIOS, VGA, Maus und Soundkarte. **Weder dieses Repository noch die
Veröffentlichungen enthalten Spieldaten** – man braucht eine eigene Kopie des Spiels.

> **Stand:** Version 0.3.2, spielbar auf dem Analogue Pocket. Vorspann, Menüs, Videos, Rennen auf allen sechs Strecken und
> Spielstände funktionieren. Das Spiel wurde am Gerät durchgespielt.

## Installation

1. Das Archiv der Veröffentlichung ins Hauptverzeichnis der SD-Karte entpacken und die Ordner zusammenführen.
2. Das Spiel von GOG.com am Computer installieren (deutsche, englische oder französische Fassung). Je Sprache kommen zwei Dateien nach
   `Assets/megarace2/common/` auf der SD-Karte:

   | Datei auf der SD-Karte | Inhalt |
   |---|---|
   | `megarace2-XX.gog` | die Datei `MEGARACE2.gog` aus dem Spielordner, unverändert |
   | `megarace2-XX.zip` | ein selbst gepacktes ZIP: `M.EXE`, alle Dateien `*.INI`, `*.DIG`, `*.HLZ` und `*.DAT` sowie die Ordner `CARS`, `DATA640`, `MUSIC`, `OBJS`, `RESO`, `SFX`, `SOURIS` und `TEXTE` |

   `XX` steht für die Sprache: `de`, `en` oder `fr`. Eine Sprache genügt, mehrere nebeneinander gehen auch.
   Der ganze Spielordner ohne `MEGARACE2.gog` geht auch. Geprüfte Dateien:

   | Sprache | Datei | Größe | MD5 |
   |---|---|---|---|
   | Deutsch (`de`) | `MEGARACE2.gog` | 899.244.032 Byte | `ae6092ebf8704a9fb207cb8351136239` |
   | | `M.EXE` | 1.112.031 Byte | `f8649e7e36fa77ee3d812288df3bac55` |
   | English (`en`) | `MEGARACE2.gog` | 913.346.560 Byte | `707cae769d3fb7783fa482c2ba9c2625` |
   | | `M.EXE` | 1.110.335 Byte | `a6c3421d5dedfc84b56f11b5b24c3475` |
   | Français (`fr`) | `MEGARACE2.gog` | 872.980.480 Byte | `6c272fd4e9e00e9a507c4f65c254f013` |
   | | `M.EXE` | 1.112.015 Byte | `9b0bc7842f73d18b6d84ff32c7699004` |

   ```
   SHA-256
   4ce2fb3f628c9db3e7107199727fba72ca5f874e397966f53a2b43b6fdc8eac5  de MEGARACE2.gog
   3d9c967a00c6dd15814adff51f09d830608c5c5c11cfdfe45a075e6fc64524fa  de M.EXE
   825c2e7aef595d6e48954844e6b7c4a6609e09eb6dcf20669392e522979fb866  en MEGARACE2.gog
   146a180879a7229b63455d1e828393a9490552b6af3145e78cb5df0ede085920  en M.EXE
   dbc156c6f460ff4ced50035258ccb8a5ac704007752edc83996a46b3f7e3bf79  fr MEGARACE2.gog
   03e3f879c412a090351c44447d1694df19ab062d99ed2b82f171ff2b440fd9a2  fr M.EXE
   ```

   `M.EXE` muss genau eine dieser Fassungen sein. Programme wie pupdate und Pocket Sync können die Dateien nicht herunterladen.

3. *MegaRace II* in der Core-Liste des Pocket starten (Gruppe *Computer*) und den Eintrag der eigenen Sprache wählen. Jede
   Sprache hat eigene Einstellungen und Spielstände.

## Steuerung

| Knopf | Im Rennen | In den Menüs |
|---|---|---|
| Steuerkreuz, linker Stick | Lenken | Zeiger bewegen |
| A | Gas | Klicken; „Ja“ bei Rückfragen des Spiels |
| B | Bremse | Zurück; „Nein“ bei Rückfragen des Spiels |
| R / L | Nach vorn / hinten feuern | Namensfeld: nächster / voriger Buchstabe |
| X | Nächste Frontwaffe | Rechtsklick; Namensfeld: Buchstaben löschen |
| Y | Nächste Heckwaffe | Namensfeld: Buchstaben anhängen |
| Start | Pausenleiste; Video überspringen | Zurück |
| Select | Nach hinten feuern | Eingabetaste |

In der Pausenleiste bewegt das Steuerkreuz den Zeiger, A klickt. Im Dock dienen die Auslöser als Gas und Bremse. Die
Belegung setzt die Standardtasten des Spiels voraus.

### Grafikstufe und Tempo

Das Spiel gibt seine Bildrate selbst vor: bei freier Fahrt 25 Bilder pro Sekunde, auf der Ideallinie je nach Wagentempo
etwa 12 bis 40. Kommt die Hardware nicht nach, lässt das Spiel keine Bilder aus, sondern wird langsamer; der Core holt
Rückstände bis 240 ms auf.

Im Setup des Spiels gibt es zwei Grafikstufen, *Niedrig* und *Hoch* (voreingestellt). Im Simulator, je Strecke 75
Sekunden gemessen, laufen die Rennen in „Hoch“ mit durchschnittlich 22 bis 25 Bildern pro Sekunde im vorgesehenen Tempo; nur in den vollsten
Szenen von Strecke 4 entsteht Rückstand (im Mittel des Laufs 1,6 %).

Rennen und Videos gibt der Core mit den 400 Zeilen des Spiels aus. *Core Settings > Races and videos* im Menü des Pocket
stellt auf 480 Zeilen um, in der Hand und am Dock; das gilt sofort und bleibt gespeichert.

Einstellungen und Spielstände liegen im Ordner `Saves` des Pocket. Speichern kann das Spiel nur zwischen zwei Rennen
einer Meisterschaft. Das Bild neben der Liste zeigt, was im Platz steckt.

### Spielstände benennen

Das geht ohne Tastatur: im Lade- und Speichermenü einen Platz anklicken, mit L und R den Buchstaben wählen, mit Y den nächsten
anhängen, mit X löschen. Der erste Druck ersetzt den Vorgabenamen „Nicht speichern“. Der Name wird beim Speichern übernommen.
Um einen vorhandenen Spielstand umzubenennen, lädt man ihn, ändert den Namen und speichert auf denselben Platz. Das Laden
ersetzt die laufende Meisterschaft, sie also vorher speichern. Wiedergaben lassen sich beim Speichern nach einem Rennen
genauso benennen.

### Spielmechanik

Wie sich die Gegner verhalten, wie das Rubber Banding arbeitet und was Wagen und Waffen wirklich bewirken, steht in
[Spielmechanik](docs/SPIELMECHANIK.md).

## Funktionsweise

Der Core ist ein Programm für [openfpgaOS](https://github.com/openfpgaOS), das auf dem FPGA des Pocket eine
RISC-V-CPU mit 95 MHz, eine kleine Grafikeinheit, Bild und Ton bereitstellt. Darauf liefert dieses Projekt, was das
Spiel braucht:

- einen Übersetzer, der x86-Code (386 und FPU) blockweise in RISC-V-Code umwandelt, und einen Interpreter für den Rest
- die benutzten Funktionen von DOS, DOS-Extender, BIOS, VGA, VESA, Maus, CD-Laufwerk und Sound Blaster
- das CD-Abbild und die Dateien des Spiels, gelesen von der SD-Karte

Das Repository enthält weder Code noch Daten aus dem Spiel. Der Quelltext nennt nur die Adressen, an denen das Projekt
eingreift, etwa um ein fertiges Bild auf den Schirm zu kopieren. Die Routinen des Spiels laufen immer aus der eigenen `M.EXE`.

Es ist kein allgemeiner DOS-Emulator; andere Spiele laufen nicht.

## Bauen

Nötig sind Docker, Git, eine Shell und Python 3. Im Hauptverzeichnis des Repositorys:

```sh
tools/setup.sh                      # einmalig: holt das openfpgaOS-SDK, baut das Compiler-Image
tools/pocket.sh                     # build/megarace2.elf
python3 -I tools/paket.py           # dist/megarace2-pocket-v0.3.2.zip
tools/deploy.sh <SD-Karte> <Spielordner>   # kopiert Paket und eigene Spieldateien auf die Karte
```

`deploy.sh` packt auch `megarace2-XX.zip` aus dem Spielordner. Aufbau, Tests und Grenzen stehen in
[docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md).

## Verwendete Projekte

- [openfpgaOS und sein SDK](https://github.com/openfpgaOS/openfpgaSDK) von ThinkElastic (Apache-2.0): FPGA-Core,
  Betriebssystem und Bibliotheken. Die Veröffentlichung enthält einen geänderten Bau, siehe [fpga/README.md](fpga/README.md); im Bitstream
  stecken Teile Dritter, siehe [docs/openfpgaCore_NOTICE.txt](docs/openfpgaCore_NOTICE.txt).
- [musl](https://musl.libc.org/) (MIT): die C-Bibliothek
- libgcc (GPL-3.0-or-later mit GCC Runtime Library Exception): Hilfsroutinen des Compilers
- [Cephes](https://www.netlib.org/cephes/) von Stephen L. Moshier: Polynomkoeffizienten für Sinus, Kosinus und
  Arkustangens

Die vollständigen Lizenztexte und Hinweise stehen in `Cores/laserrapt0r.MegaRace2/LICENSE.txt` im Archiv der
Veröffentlichung.

*MegaRace II* gehört den jeweiligen Rechteinhabern. Dieses Projekt steht in keiner Verbindung zu ihnen, GOG oder Analogue.
Das Plattformbild wurde für dieses Projekt erstellt und verwendet keine Grafik aus dem Spiel.

## Einsatz von KI

Dieses Projekt ist mit KI entstanden: Quellcode, Tests, Dokumentation und das Skript für das Plattformbild hat Claude
(Anthropic) mit Claude Code geschrieben; laserrapt0r hat die Vorgaben gemacht und den Core am Pocket ausprobiert. Im Core selbst
läuft keine KI.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Sie gilt für die Dateien dieses Repositorys, nicht für das Spiel.
