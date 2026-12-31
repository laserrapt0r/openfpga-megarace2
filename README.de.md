<img src="docs/platform.png" alt="MegaRace 2" width="521">

# MegaRace 2 für den Analogue Pocket

[English](README.md) · **Deutsch**

Ein [openFPGA](https://www.analogue.co/developer)-Core, der das DOS-Spiel *MegaRace 2* (Cryo Interactive / Mindscape,
1996) auf dem Analogue Pocket spielt.

Der Core führt das **unveränderte Originalprogramm** von der SD-Karte aus: Er übersetzt den x86-Code, während das Spiel
läuft, und beantwortet dessen Aufrufe an DOS, BIOS, VGA, Maus und Soundkarte. **Weder dieses Repository noch die
Veröffentlichungen enthalten Spieldaten** – man braucht eine eigene Kopie des Spiels.

> **Stand:** Version 1.0.2, spielbar auf dem Analogue Pocket. Vorspann, Menüs, Videos, Rennen auf allen sechs Strecken und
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

3. *MegaRace 2* in der Core-Liste des Pocket starten (Gruppe *Computer*) und den Eintrag der eigenen Sprache wählen. Jede
   Sprache hat eigene Einstellungen und Spielstände.

## Steuerung

| Knopf | Im Rennen | In den Menüs |
|---|---|---|
| Steuerkreuz, linker Stick | Lenken | Zeiger bewegen |
| A | Gas | Klicken; „Ja“ bei Rückfragen des Spiels; auf dem gewählten Namen: Buchstaben anhängen |
| B | Bremse | Zurück; „Nein“ bei Rückfragen des Spiels; in der Namensliste: Buchstaben löschen |
| R / L | Nach vorn / hinten feuern | Namensfeld: nächster / voriger Buchstabe |
| X | Nächste Frontwaffe | Rechtsklick |
| Y | Nächste Heckwaffe | |
| Start | Pausenleiste; Video überspringen | Zurück |
| Select | Nach hinten feuern | Eingabetaste; Spielstände: neuen Namen übernehmen |

In der Pausenleiste bewegt das Steuerkreuz den Zeiger, A klickt. Im Dock dienen die Auslöser als Gas und Bremse. Die
Belegung setzt die Standardtasten des Spiels voraus.

### Tastatur und Maus

Am Dock lassen sich eine USB-Tastatur und eine USB-Maus neben dem Controller benutzen. Sie arbeiten wie am PC: Die Maus bedient die
Menüs und die Pausenleiste, die Tastatur gilt mit den Tasten des Spiels (Pfeiltasten: lenken, Gas, Bremse; Leertaste /
Eingabetaste: nach vorn / hinten feuern; Tab / rechte Umschalttaste: nächste Front- / Heckwaffe; Esc: Pausenleiste, zurück). Namen
lassen sich direkt tippen. Die Belegung richtet sich nach der Sprache des Spiels: QWERTZ für Deutsch, QWERTY für Englisch, AZERTY
für Französisch.

*Core Settings > Mouse speed (Dock)* stellt das Zeigertempo ein.

### Analogizer

Mit einem Analogizer-Adapter im Modulschacht gibt der Core das Bild auch auf analogen Bildschirmen aus. Unter *Core Settings*:

| Eintrag | Wirkung |
|---|---|
| Enable Analogizer | schaltet die Ausgabe ein |
| Analogizer Video Out | Signalart: RGBS, RGsB, YPbPr, Y/C oder RGBHV (*SC*, 31 kHz); *Y/C PAL* funktioniert nur zusammen mit *576i PAL* |
| Analogizer 15kHz Timing | 240p, 480i NTSC oder 576i PAL; die Halbbild-Arten zeigen alle Zeilen, Menütext bleibt damit lesbar |
| Pocket LCD | schaltet den Bildschirm des Pocket ab, solange die Ausgabe an ist |
| SNAC Adapter | PlayStation-Controller am Adapter; L2 / R2 sind Bremse und Gas |

*Enable Analogizer* und *SNAC Adapter* nur mit eingestecktem Adapter verwenden, nie mit einem Spielmodul im Schacht. Solange die Ausgabe eingeschaltet ist, haben Rennen und Videos immer 480 Zeilen.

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

### Cheats

Unter *Core Settings* im Menü des Pocket, alle ab Werk aus. Sie wirken ohne Neustart, und der Pocket merkt sich die Auswahl.

| Eintrag | Wirkung |
|---|---|
| Top speed +33% | höheres Höchsttempo |
| No damage | Energie bleibt voll, der Schild hält |
| Endless ammo | Munition nimmt nicht ab |
| Money | 99.999 $ zu Beginn einer neuen Meisterschaft oder dauerhaft |
| Start track | eine neue Meisterschaft beginnt auf dieser Strecke |
| Laps | 1 bis 5 Runden je Rennen |
| Track map | Streckenkarte im Rennen |
| Quit = finish | ein abgebrochenes Rennen zählt mit dem aktuellen Platz |

Tempo, Startgeld, Karte und Abbruch sind Startparameter des Originalspiels, die übrigen gehören zum Core.

### Spielstände benennen

Im Lade- und Speichermenü einen Platz anklicken und den Zeiger auf dem Namen lassen:

- **L / R** wechseln den letzten Buchstaben, **A** hängt einen an, **B** löscht einen. Der erste Druck ersetzt den Vorgabenamen „Nicht speichern“.
- Mit Tastatur einfach tippen.
- **Select** oder die Eingabetaste benennt den Spielstand auf diesem Platz um. Der Spielstand selbst bleibt unverändert.

Ein neuer Spielstand bekommt seinen Namen beim Speichern. Ohne Select, Eingabetaste oder Speichern verfällt die Änderung,
sobald man einen anderen Platz wählt. Wiedergaben lassen sich beim Speichern nach einem Rennen genauso benennen; dort speichern
Select und Eingabetaste die Wiedergabe.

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
python3 -I tools/paket.py           # dist/megarace2-pocket-v1.0.2.zip
tools/deploy.sh <SD-Karte> <Spielordner>   # kopiert Paket und eigene Spieldateien auf die Karte
```

`deploy.sh` packt auch `megarace2-XX.zip` aus dem Spielordner. Aufbau, Tests und Grenzen stehen in
[docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md).

## Verwendete Projekte

- [openfpgaOS und sein SDK](https://github.com/openfpgaOS/openfpgaSDK) von ThinkElastic (Apache-2.0): FPGA-Core,
  Betriebssystem und Bibliotheken. Die Veröffentlichung enthält einen geänderten Bau, siehe [fpga/README.md](fpga/README.md); im Bitstream
  stecken Teile Dritter, siehe [docs/openfpgaCore_NOTICE.txt](docs/openfpgaCore_NOTICE.txt). Einer davon, die Anbindung für
  PlayStation-Controller von Katsumi Degawa, ist nur für nicht-kommerzielle Nutzung frei.
- [musl](https://musl.libc.org/) (MIT): die C-Bibliothek
- libgcc (GPL-3.0-or-later mit GCC Runtime Library Exception): Hilfsroutinen des Compilers
- [Cephes](https://www.netlib.org/cephes/) von Stephen L. Moshier: Polynomkoeffizienten für Sinus, Kosinus und
  Arkustangens

Die vollständigen Lizenztexte und Hinweise stehen in `Cores/laserrapt0r.MegaRace2/LICENSE.txt` im Archiv der
Veröffentlichung.

*MegaRace 2* gehört den jeweiligen Rechteinhabern. Dieses Projekt steht in keiner Verbindung zu ihnen, GOG oder Analogue.
Das Plattformbild wurde für dieses Projekt erstellt und verwendet keine Grafik aus dem Spiel.

## Einsatz von KI

Dieses Projekt ist mit KI entstanden: Quellcode, Tests, Dokumentation und das Skript für das Plattformbild hat Claude
(Anthropic) mit Claude Code geschrieben; laserrapt0r hat die Vorgaben gemacht und den Core am Pocket ausprobiert. Im Core selbst
läuft keine KI.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Sie gilt für die Dateien dieses Repositorys, nicht für das Spiel.
