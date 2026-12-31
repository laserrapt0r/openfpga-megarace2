# Entwicklung

## Aufbau

| Datei | Inhalt |
|---|---|
| `src/dec.c`, `src/x86.h` | Befehle zerlegen, Prozessorzustand |
| `src/interp.c` | Interpreter für 386 und FPU (Bezugsgröße für die Tests) |
| `src/jit.c` | Übersetzer x86 → RV32IMAFC, blockweise; Unbekanntes geht an den Interpreter |
| `src/stellen.h` | erzeugt von `tools/stellen.py`: Adressen von Befehlen mit krummen Speicherzugriffen, keine Befehle |
| `src/dos.c` | DOS, DPMI, BIOS, VESA, Maus, CD-Laufwerk (MSCDEX) |
| `src/hw.c` | Zeitgeber, Unterbrechungen, Tastatur, VGA-Register |
| `src/ton.c` | Sound Blaster 16 mit DMA |
| `src/spiel.c` | Stellen im Programm, an denen eigener Code übernimmt |
| `src/platte.c` | Dateien aus ZIP und CD-Abbild, geänderte Dateien im Speicher und in der Sicherung |
| `src/pruef.h` | Prüfbau: Übersetzer gegen Interpreter |
| `pocket/main.c`, `pocket/bild.c` | Bild, Ton, Knöpfe, Speichern auf dem Pocket |
| `host/main.c` | Lauf am PC ohne Fenster (Interpreter, Bilder) |
| `tools/` | Bau, Paket, Kopieren auf die Karte |

`tools/setup.sh` holt das openfpgaOS-SDK in einer festen Fassung (anderer Ort: `OPENFPGA_SDK=`) und baut das
Docker-Image mit dem RISC-V-Compiler. Nur `pocket/bild.c` darf `of_gpu.h` einbinden.

## Am PC

    host/bau.sh && JEDES=1000 TASTEN="1000:1,1120:4097" build/mr2 <Ordner> <Ausgabe> 30 GAME

Der Ordner braucht `megarace2.gog` und `megarace2.zip` (am PC ohne Sprachkürzel, jede Fassung geht). `TASTEN` ist `ms:Taste` (losgelassen: +4096), `MAUS` ist
`ms:x:y:Knöpfe`, `SETZE` schreibt Speicherworte (`ms:Adresse:Wert`, hexadezimal), `SICHERUNG` lädt eine `sicherung.bin`
aus einem früheren Lauf.

## Prüfbauten für Pocket und Simulator

    ELF=t.elf tools/pocket.sh -DSKRIPT -DMESSEN -DPROTOKOLL       # Tasten und Maus aus tasten.txt und maus.txt
    ELF=k.elf tools/pocket.sh -DKNOEPFE -DMESSEN -DPROTOKOLL      # Knöpfe aus tasten.txt (ms:Maske), prüft die Belegung mit
    ELF=p.elf tools/pocket.sh -DSKRIPT -DPRUEF_AB=30000           # ab 30 s jeden Block mit dem Interpreter vergleichen
    QSIM=<Programm> ELF=t.elf tools/pocket.sh --sim <Ordner> <Ausgabe>

`-DFEST` (mit `-DDEMO -DKNOEPFE -DMESSEN -DOHNE_VORLESEN`, s. `pocket/fest.h`) hält die Spieluhr an, solange gerechnet wird: Jede Fassung fährt Bild für Bild dieselbe Fahrt, Rechenzeiten sind direkt vergleichbar
(Streuung durch die Lage des Codes bis etwa 0,5 %). `-DMESSEN` meldet jede Bildlücke über 90 ms, aufgeteilt in Übersetzen, Lesen und Warten; `-DNEUIP` nennt, was trotz Vorrat mitten im Lauf übersetzt wird.

Benutzt wurde `qsim` aus dem SDK mit eigenen Erweiterungen; sie liegen nicht in diesem Repository. Seine Uhr zählt
Befehle, nicht Takte. `MHZ=48` entspricht nach dem Taktmodell etwa dem Gerät; Zeiten daraus sind Schätzungen.
Datenplätze (`data:`) sind im Simulator schreibgeschützt. Das Schreiben der Sicherung geht dort nur mit Slot 10 als `nv` und einem `qsim`, das ihn beim Start füllt und beim Schließen ablegt.

## Grundsatz: nichts aus dem Spiel nachschreiben

Vom Spiel stehen nur Adressen, Startwerte und die Umleitungen in `src/spiel.c` im Quelltext: Bild kopieren, Bild
löschen, Blendenpause, Palette setzen, Bildtakt, Pufferwechsel. `tools/paket.py` vergleicht mit `SPIEL=<Ordner>` Paket und Quellen gegen alle
Spieldateien. Das soll so bleiben, auch wenn es Tempo kostet.

## Was man wissen muss

- **Ausgabe** (seit 0.3.0): Menüs 640 x 480, Rennen und Videos 640 x 400 (`umschalten` in `pocket/bild.c`). 400 Zeilen auf 480 zu verteilen machte jede fünfte Zeile doppelt so hoch, und mit den CRT-Filtern des Pocket wurde das Bild kleiner. Den Skaliererplatz 5 für 640 x 400 gibt es nur im eigenen Bitstream (`fpga/`), er gehört mit `os.bin` und `video.json` zusammen. Über die Core-Einstellung „Races and videos“ gibt es auch Rennen und Videos mit 480 Zeilen: `interact.json` schreibt 0xF700000C, das Programm liest es bei jedem Bild als 0x4000006C (Maustempo-Register, sonst unbenutzt). `of_interact_get` geht nicht, sein Speicherbereich ist in diesem Bitstream nicht an das Menü angeschlossen.
- **Cheats** (seit 0.3.4): Alle Einträge im Core-Menü teilen sich dieses eine Register; jeder ändert über `mask` nur seine Bits (`EINSTELLUNGEN` in `tools/paket.py`, `CH_…` in `src/dos.h`). `spiel_cheats` setzt dieselben Merker wie die Startparameter `speed`, `map`, `cheat` und `money`, `cheats_rennen` hält je Rennbild Energie, Schild, Munition und Rundenzahl. Haken 15 übergeht die Streckenauswahl des Spiels (sie braucht Pfeiltasten) und setzt die Startstrecke. Am PC: `CHEATS="ms:Bits,..."`.
- **Bild:** Menüs in VESA 0x101 (640 x 480), Videos und Rennen in Ebenen mit 320 x 400 („Hoch“) oder 320 x 200
  („Niedrig“, erkennbar an der Zeilenverdopplung in CRTC 9).
- **Palette:** Beim Seitenwechsel sagt 0x493DCC == 2, dass zu dieser Seite noch eine Palette kommt. Das Bild wird erst
  mit ihr gezeigt, sonst hat es für einen Moment falsche Farben. Bildwechsel und Palette gelten beide
  ab dem nächsten Rücklauf; `palette(1)` merkt sie darum direkt nacheinander vor.
- **Byte-Strecken** (`strecke()` in `src/jit.c`): Folgen von Laden, Ablegen, Tauschen und Umdrehen auf EAX bis EBX merken sich je Byte, in
  welchem Register es steckt. Krumme Adressen und BSWAP kosten so keine Zusammensetzung. Was am Ende niemand mehr liest, entfällt; dafür
  schaut `teile_ab()` auch hinter Sprünge. `-DGIFT` füllt solche Bytes mit Müll: Läuft das Spiel damit richtig, stimmt die Rechnung.
- **Kurze Schleifen** (`kreis()` in `src/kreis.h`): Eine Schleife, die an ihren eigenen Anfang zurückspringt und nur addiert, zählt, Bytes bewegt und
  vergleicht, wird als Ganzes übersetzt. Konstanten (auch vom Spiel umgeschriebene Operanden) und feste Adressteile stehen einmal davor, jedes
  beschriebene Byte lebt in einem eigenen Register, je Rücksprung laufen drei Durchgänge (`K_FACH`). Wichtigster Nutzer ist die Texturschleife
  der Wagen. `-DOHNE_KREIS` schaltet die Regel ab.
- **Teiler, Schieben, Segmente:** DIV und IDIV laufen als gemeinsame Codestücke (`st_div`, `st_idiv`), Schieben um CL steht direkt im Block. `EIGEN()` hindert GCC daran,
  aus `n - q*d` eine zweite Division zu machen. Ab Teilern von 65.536 rechnet `teiler()` 64/32 über den Kehrwert der FPU mit zwei Korrekturen; Überlauf und Teiler ab 2^31 gehen an die C-Fassung. Der Prüfbau vergleicht den Teiler beim Start mit 300.000 Zufallsfällen (dauert auf der Simulatoruhr etwa 7,5 s: Knöpfe entsprechend später drücken).
- **Schleifenköpfe:** Die Abfrage des Zeitbudgets steht nur an echten Zielen von Rückwärtssprüngen (`kopf_da`, `koepfe`; kurze Sprünge in `b_nah`, beim ersten Fragen durch Zerlegen geprüft). Nach einem Schritt des Interpreters wird das Budget ausdrücklich abgefragt, sonst wirkt `hw_warten` zu spät.
- **Registerteile:** `teile_ab()` verfolgt über bis zu 32 Befehle und beide Wege von Sprüngen, welche Teile (Byte 0, Byte 1, obere Hälfte) der Gastregister noch gelesen werden; tote werden nicht zusammengesetzt. `-DGIFT` schreibt an Blockausgängen Müll in die angeblich toten Teile.
- **Krumme Zugriffe:** Im Filmentpacker gelten alle Zugriffe über ESI und EDI als unausgerichtet. Ein abgefangener krummer Zugriff kostet rund 400 Takte.
- **Sprungrichtung** (`src/spruenge.h`): Bei Vorwärtssprüngen, die im Rennen meist genommen werden, liegt das Ziel direkt dahinter. `-DSPRUNGSTAT` zählt sie.
- **Seitenwechsel:** Beim Schreiben von CRTC 12 endet `jit_lauf` sofort, damit das Bild gezeigt wird, bevor das Spiel das nächste beginnt. Sonst muss es zusätzlich kopiert werden.
- **Keine nachgebauten Spielroutinen:** Der Core enthält keine Routinen, die nach dem Maschinencode des Spiels geschrieben sind, auch nicht als C-Fassung. Beschleunigt wird im Übersetzer und durch Vorausarbeiten mit der Routine des Spiels selbst. Haken dürfen Hardwarezugriffe ersetzen (Bild kopieren, löschen, Palette, Pausen) und Abläufe umordnen.
- **Film im Voraus** (`src/vorab.c`): Das Spiel entpackt den Streckenfilm immer ein Bild voraus in einen noch unberührten Puffer. Wartet es bei 0x412149 auf den Bildtakt, lässt
  der Hauptlauf dieselbe Routine (0x4154D0) mit eigenem Registersatz und Stapel ab diesem Bild weiterlaufen, bis zu `VOR_N` Bilder weit. Haken 10 übergibt fertige Puffer und überspringt den Aufruf.
  Den Nachfolger jedes Bildes nennt die Streckentabelle; an Weichen entscheidet die momentane Seitenlage. Für den anderen Weg der nächsten Weiche entsteht eine Nebenkette:
  `VOR_SOCKEL` Bilder vorweg, bis `VOR_NEBEN` erst, wenn die Hauptkette voll ist. Meist wird sie weggeworfen (in elf gemessenen Fällen achtmal), große Nebenketten (bis 70 Bilder) kosteten auf Strecke 4 über 81 s rund einen Prozentpunkt Verzug. Etwa jedes 16. Bild ist ein Einstiegsbild (Bit 31 im ersten Wort des Blocks), das nicht vom vorigen abhängt; springt das Spiel auf eines, das im Vorrat liegt, geht es dort weiter. Jeder andere Irrtum kostet nur den Vorrat.
  Die Puffer liegen 0x1F800 auseinander. Der Film füllt nur 350 Zeilen, aber bei Pause und Szenenwechsel kopiert oder löscht das Spiel 128.000 Byte (400 Zeilen); dichter gepackt (0.2.3) traf das den Nachbarpuffer. `-DRAND_PRUEF=128000` prüft den Rand; im Demo-Modus allein fällt der Fehler nicht auf. Geprüft werden Stelle auf der CD, Ausgangspuffer und Stichproben beider Bilder.
  Der Entpacker ändert eigene Befehle, darum wird ein angefangenes Bild immer fertiggestellt, bevor das Spiel selbst entpackt. `-DVORAB_PRUEF` lässt das Spiel trotzdem entpacken und vergleicht jedes Bild. Im STAT-Protokoll stehen Vorrat (Haupt- * 1000 + Nebenkette), Treffer, Fehlgriffe, Weichen und Einstiege.
  `vorab_schritt` arbeitet in einem Zug weiter, bis eine Unterbrechung ansteht (`hw_faellig`), und stellt sie nie selbst zu: Das darf nur der Hauptlauf mit den Registern des Spiels.
- **Rücksprung:** Bleibt der Wagen hängen, setzt das Spiel den Film um 1 bis etwa 12 Bilder zurück, lässt ihn oft stehen und springt dann wieder vor. `beiseite()` legt die Ketten dafür weg; sie werden wieder angehängt, wenn die neue Kette
  dort ankommt (`anhaengen`), wenn das Spiel die Lücke selbst schließt oder wenn es mitten in ihnen auf einem Einstiegsbild landet. `-DFALSCH_LOG` (mit `-DPROTOKOLL`) schreibt jeden Fehlgriff mit. Ob das Spiel kurz vor einer
  beiseite gelegten Kette steht, sagt `vor_ihr()` nach der Lage auf der CD oder, über den Rundenanfang hinweg, nach der Streckentabelle (`NAH`).
- **Sprungziele** (seit 0.2.15): Ist der Vorrat leer, müsste das Spiel an jedem Sprung im Film (Ziellinie, Weichen) zwei Bilder selbst entpacken und an einer neuen Stelle der Karte lesen. `ziele_suchen()` folgt dafür einmal der Streckentabelle; zu jedem Ziel
  liegen die ersten `Z_L` Bilder als eigene Kette (ab `K[2]`) bereit. Das geht nur bei Einstiegsbildern; andere Ziele bleiben außen vor. Wird eine Kette gebraucht, wird sie zur Hauptkette (`vorab_holen`) oder an eine knappe Hauptkette angehängt (`beginnen`) und danach neu entpackt.
  Die Blöcke der letzten `N_ALT` gezeigten Bilder bleiben für Rücksprünge liegen. Nachgestellt mit `T=76` (Rechenleistung), `-DSD_US=50000` und `-DDEMO -DDEMO_ECHT -DDEMO_LAUF=2`: ein gewöhnliches Rennen im dritten Lauf (vier Wagen, keine Waffen), in dem der Rechner lenkt.
  Haltezeit des Bildes am Sprung vorher 240 bis 365 ms, jetzt 27 bis 50 ms. `-DLESELOG` schreibt jeden Kartenzugriff, auf den das Spiel warten muss.
- **Standbilder** (seit 0.2.20): Fährt der Wagen langsam oder gegen die Richtung (0x4A37BC == 0), zeigt das Spiel statt des laufenden Films einzelne Einstiegsbilder, etwa alle 16 Bilder ein anderes. Die Streckentabelle nennt sie je Bild bei 0x08 (nach vorn) und 0x0A (nach hinten).
  `wende()` hält die um die Stelle des Wagens (0x4A3704) herum als mitwandernde Ziele bereit (`WENDE`, je `Z_W` Bilder). Bilder, die mehr als 15 ms zu spät kamen, auf einer Fahrt mit vielen Drehern: vorher 28 bis 47, jetzt 9 bis 25.
- **Kopierschleifen** (`kopierschleife()` in `src/jit.c`, seit 0.2.20): Schleifen, die nur Doppelworte von einem Zeiger zum anderen tragen, kopiert der Übersetzer bis auf den letzten Durchgang am Stück, höchstens 16 KB auf einmal. 10 statt 15 Takte je Doppelwort. `-DJIT_PRUEF` lässt die Regel weg, weil es Durchgang für Durchgang vergleicht.
- **Endlosschleife beim Zusammenstoß** (Haken 14, seit 0.2.20): Nach einem Zusammenstoß schiebt das Spiel zwei Wagen in Schritten von 1/32 ihres Abstands auseinander. Liegt der unter 32 Einheiten, ist der Schritt 0, und das Originalprogramm hängt. Der Haken legt dann den Schritt 8 ab.
- **Verlorene Lesebefehle** (`pocket/lesen.c`, seit 0.2.20): Am Gerät kann ein Lesebefehl an die Karte verloren gehen. Er wird nie fertig, und solange das OS ihn nicht aufgibt (2 s, nur bei laufendem 1-kHz-Zeitgeber), lehnt es jeden weiteren ab. Alle Zugriffe laufen deshalb über den asynchronen Weg mit Frist (`VL_FRIST`), Freigabe (`retten`) und Wiederholung
  (`VL_GEDULD`). Die Zeit bis dahin läuft seit 1.0.2 nicht, solange das Menü des Pocket offen ist (`wach_us()`, der Bildzähler steht dann). `-DVERLOREN=n` lässt im Simulator jeden n-ten Befehl verschwinden (braucht `-DSD_US`), `-DLESESPUR` schreibt jeden Zugriff mit.
- **Schnelle Meisterschaft zum Prüfen:** `-DKURZRENNEN=n` setzt die Rundenzahl (0 lässt sie) und lässt den eigenen Wagen gewinnen, `-DRENNZEIT=ms` beendet jedes Rennen nach dieser Zeit, `-DUHR_AB=us` lässt die Uhr später beginnen.
- **Bild und Palette zugleich** (`sicherer_zeitpunkt` in `pocket/bild.c`, seit 0.2.10): Die Bildausgabe des OS übernimmt ein vorgemerktes Bild am Rücklauf, in den ersten 18 Zeilen danach aber auch sofort; eine Palette gilt
  dagegen erst ab dem nächsten Rücklauf. Fiel ein Wechsel in dieses Fenster oder zwischen beide Aufträge, stand das neue Bild einen Durchgang lang mit alten Farben da. Der Streckenfilm wechselt im Rennen etwa ein- bis zweimal je Sekunde rund die Hälfte der Farben,
  das blitzte hell auf. Kommt mit dem Bild eine neue Palette, wartet `gpu_zeigen` auf die fertige Kopie und meidet 1,2 ms nach und 0,9 ms vor dem Rücklauf.
  Bis 0.2.11 rechnete diese Regel fest mit 60 Hz. Das stimmt nur am Dock (siehe „Bildfrequenz“). Jetzt schätzt `abstand()` die Länge eines Durchgangs bei jedem Bild vorsichtig nach unten, und eine zweite Palette im selben Durchgang wird abgewartet, weil das OS sie erst einen
  Rücklauf später auflegt. Zählt das OS keine Rückläufe oder bleibt der Zähler stehen, wird nicht gewartet.
  Seit 0.3.3 zählt `abstand()` außerdem mit, ob ein Bild später kommt als erwartet: Dann stellt das OS für diesen Durchgang auf 514 bis 525 Zeilen zurück, und die alte Schätzung (bis 23 ms) war zu lang. Das traf vor allem Szenen- und Filmwechsel, nachgestellt mit `-DSD_US=12000`: vorher 3 „BLITZ“ in 127 Farbwechseln, jetzt 0 in 126.
  Das erste Bild nach einer Pause wartet, bis seine Farben 4 ms lang stehen: Am Rennbeginn setzt das Spiel erst kurz die vollen, dann schwarze Farben und blendet auf; das volle Bild war 12 bis 40 ms zu sehen.
  Prüfbau `-DBLITZPRUEF` (`pocket/blitz.h`, mit `-DPAL_ECHT`): schreibt die Helligkeit jedes sichtbaren Zustands; „SPRUNG“ heißt altes Bild mit ganz anderen Farben. `-DSCHUTZ_ALT` rechnet wie bis 0.3.2.
  Bei Blenden setzt das Spiel alle 4 ms eine Palette. Das OS hält davon stets die neueste zurück, solange die vorige noch nicht gilt; frei ist der Weg deshalb erst zwei Rückläufe nach der letzten (`farben_frei`). Bis 0.3.2 zählte der Core diesen
  Aufschub nur einmal, das erste Bild nach einer Blende stand dann einen Durchgang lang mit den alten Farben da.
- **Bildfrequenz:** openfpgaOS 1.0.0 stellt die Zeilenzahl in der Hand selbst ein (514 bis 750 Zeilen, 61 bis 42 Hz): Es misst den Abstand der letzten beiden Bilder und teilt ihn in gleich lange Durchgänge. Am Dock und mit Analogizer bleibt es immer bei 525 Zeilen
  (60 Hz), auch wenn das Programm etwas anderes verlangt (Quelle: `video.c` in openfpgaCore, am Gerät nicht nachgemessen). Das Rennen verlangt keinen festen Abstand: über alle Strecken 35 ms (31 % der Bilder), 40 ms (37 %), 45 ms (13 %), 50 ms (6 %), der Rest 30 und 55 bis 90 ms.
  Darum ist jede feste Frequenz in der Hand ungleichmäßiger als die Regelung des OS. Abweichung der Standzeit vom verlangten Abstand, nachgerechnet aus Messläufen (alle Strecken „Hoch“, je 73 s): Regelung des OS 2,7 ms, fest 57 Hz 5,2, fest 50 Hz 5,4, fest 60 Hz 5,7, Umschalten höchstens alle 2 s 4,4 ms.
  Vorgabe ist deshalb `BILDZEILEN` 0 (das OS regelt). `-DBILDZEILEN=630` stellt zum Vergleich fest 50 Hz ein; am Dock bleibt es wirkungslos.
  Auch nicht gebaut: Bilder absichtlich später zeigen (12 ms nach Beginn statt sofort: 0,1 ms gleichmäßiger, aber 5 ms später) und Rückstand langsamer aufholen (höchstens 5 ms je Bild: kein messbarer Unterschied).
- **Bild mit neuen Farben sofort zeigen** (Haken 4): Folgt zur neuen Seite eine Palette, wartet das Bild auf sie. Bis 0.2.11 lief das Spiel nach dem Setzen der Farben erst bis zu 10 ms weiter, bevor der Hauptlauf das Bild zeigte; jetzt endet `jit_lauf` dort sofort.
- **Prüfen der Bildwechsel** (`pocket/bildtest.h`): Der Simulator kennt keine Bildwechsel. `-DBILDTEST=2` lässt einen Bildschirm nach der Uhr mitlaufen, der wie das OS in der Hand regelt, `=1` einen festen mit 525 Zeilen (Dock), `=3` meldet dem Programm keine Bildwechsel. Je Bild steht im Protokoll,
  ab wann es zu sehen ist; „BLITZ“ heißt, dass Bild und Farben verschiedene Rückläufe trafen. Dazu `-DBILDLOG` (verlangter Abstand), `-DPAL_ECHT` und `-DGPU_US=7000`. `-DBILD_ALT` schaltet beide Änderungen ab (Verhalten von 0.2.11).
  Mittlere Abweichung im Lauf, vorher und jetzt: in der Hand 3,1 und 2,9 ms, am Dock 6,1 und 5,8 ms; „BLITZ“ im Rennen in der Hand bei 603 Farbwechseln 12 und 0, am Dock 0 und 0. Zählt das OS keine Bildwechsel, bleibt diese Schutzregel wirkungslos (23 von 604).
- **Start und Vorspann:** Der Starter `MEGARACE.EXE` ruft `M.EXE` zuerst ohne Zusatz auf und nur nach Rückgabewert 100 mit `GAME`; mit `GAME` entfällt der Vorspann. Der Core macht es seit 0.2.14 genauso (`dos_code`).
  Davor misst das Spiel mit `TEST25.UBB`, ob es 25 Bilder/s schafft (kein Bild über 45 ms, 5 s lang), und nimmt sonst `INTRO12.UBB`. `spiel_vorbereiten` lockert die Grenze und beendet den Test nach dem ersten Bild. Prüfläufe müssen den Vorspann mit START ab etwa 8,5 s überspringen.
- **Fahrzeugauswahl:** Der Wagen dreht sich je Bild um einen festen Schritt; das Spiel wartet je Bild mindestens fünf Uhrschritte (25 ms, also höchstens 40 Bilder/s). Langsamere Bilder heißen langsamere Drehung.
- **Menübild ohne Kopie** (seit 0.3.0): Die Grafikeinheit liest das fertige Menübild direkt aus dem Speicher des Spiels (`ganz_q`), das Spiel läuft erst weiter, wenn sie fertig ist. Der Bildspeicher bleibt solange veraltet; braucht ihn doch jemand, holt `ganz_fest` den Inhalt aus dem gezeigten Bild zurück (`-DGANZ_PRUEF` vergleicht Byte für Byte).
  Fahrzeugauswahl im Taktmodell: vorher 28,7 ms je Bild, jetzt 25,0 (Obergrenze des Spiels), auch mit angenommenen 5 ms für die Grafikeinheit (`-DGPU_US=5000`). Hauptmenü 24,5 und 17 ms.
- **Pausen des Spiels:** 0x40EE3E wartet fest nach der Uhr (je rund 0,45 s am Anfang und Ende eines Rennens), 0x4002FF auf das Loslassen aller Tasten. Das sind keine Ruckler. Die Videos wechseln im Takt der Tonpuffer (3 oder 4 zu 23,2 ms je Bild).
- **Bildabstände auswerten:** 0x4A37D0 gehört in der BILDLOG-Zeile zum Abstand vor diesem Bild, nicht zu dem danach. Im Taktmodell kommen damit je Fahrt (300 bis 1900 Bilder, viele Dreher) 1 bis 4 Bilder mehr als 15 ms zu spät.
- **Fenster der Grafikkarte:** Nach `vesa_ganz` wird das Fenster bei A0000 nicht mitgezogen (`fenster_alt`), erst der nächste Bankaufruf holt es. Nur geänderte Zeilen zu schreiben war langsamer (31 statt 35 Bilder/s).
- **Dateivorrat** (`vorrat[]` in `src/platte.c`, seit 0.2.10): Bei jedem Menüpunkt unter dem Mauszeiger öffnet das Spiel seine `MENUn.SPR` neu (234 bis 583 KB entpackt). Entpackte Dateien ab 16 KB bleiben deshalb in Bildpuffern des Filmvorrats liegen
  (`vorab_leihen`, höchstens 64 Puffer), der am längsten unbenutzte Inhalt weicht zuerst. Sobald der Film im Voraus entpackt wird, räumt `platte_raeumen` alles; noch offene Dateien ziehen in eigenen Speicher um.
  `-DVORRAT_PRUEF` (mit `-DPROTOKOLL`) vergleicht jeden Treffer mit frisch Entpacktem. `-DPROTOKOLL` meldet Bildabstände über 75 ms als „LUECKE“. `-DPAL_ECHT` lässt Knopf-Prüfbauten die Palette auf dem Weg der Auslieferung setzen.
- **Hintergrund bei stehendem Film** (Haken 8, 0x412E60): Das Spiel holt ihn aus seinem Zwischenspeicher. Liest die Grafikeinheit den Puffer noch, bekommt es einen freien. Kopiert wird von der Routine des Spiels.
- **Speicher:** Das Spiel fordert nur beim Start Speicher an, bis 0xBC3000. Darum endet der Gast bei 14 MB (`GAST`), der Rest gehört dem Vorrat.
- **Lesen von der Karte** (`pocket/lesen.c`): Ein Lesebefehl an den Pocket dauert laut OS-Quellen Millisekunden (dort ist von etwa 25 ms die Rede), und das OS hält das Programm so lange an. Der Vorleser holt den Film
  darum in Stücken zu 64 KB mit `of_file_read_async`. Solange das läuft, lehnt das OS jeden anderen Zugriff ab: vorher `lesen_ruhe()`. Lehnt es dreimal mit Fehler ab, wird wieder gewöhnlich gelesen.
  **Der Simulator liest ohne Zeitverlust.** Für Tempomessungen `-DSD_US=12000` (Antwortzeit in µs, dazu 5 MB/s) verwenden, `-DOHNE_VORLESEN` zum Vergleich. Der Verzug allein genügt nicht, das Spiel verlangt dann weniger Bilder: immer auch Bilder je Sekunde vergleichen.
  Den Auslieferungsweg prüft nur ein Simulator, der `READ_ASYNC`, `ASYNC_POLL` und `SLOT_FIND` kennt.
- **Schlafen** (`schlafen` in `pocket/main.c`, seit 0.2.8): Steht das Spiel in einer von acht Schleifen, die nur den Taktzähler lesen (`wartet_nur`), oder in einer Blendenpause, schläft der Prozessor mit `wfi`, bis ihn der 1-kHz-Zeitgeber des OS weckt. Nur wenn der letzte Durchgang ausschließlich gewartet hat, der Vorrat nichts zu tun hat und bis zur nächsten Unterbrechung mindestens 1,2 ms bleiben.
  **Der Zeitgeber darf nie laufen, während nebenher gelesen wird** (`lesen_frei`): Ist er an, verschiebt das OS die Kopie des Gelesenen auf seine nächsten Schläge; würde er dann abgeschaltet, käme sie nie an und das Spiel hinge.
  Der Simulator behandelt `wfi` als leeren Befehl. Prüfbauten warten darum stattdessen 1 ms; „Schlaf“ in der STAT-Zeile zählt das mit. Das echte Schlafen und Wecken ist erst am Gerät prüfbar.
- **Tasten:** Steht eine Taste an, läuft der Hauptlauf nur kurze Stücke (`hw_taste_wartet`). Sonst kann in rechenintensiven Menüs bei jeder Abfrage schon wieder der Zeitgeber fällig sein, der Vorrang hat.
- **Übersetzen auf Vorrat** (`jit_voraus()` in `src/jit.c`): Ein neuer Block kostet rund 1 ms und jedes `fence.i` dazu beide Caches. Vorher fielen im ersten Rennen bis zu 170 Blöcke in ein Bild (Lücken bis 240 ms).
  Jetzt merkt sich `spaeter()` jedes Ziel direkter Sprünge und Rufe, die Stellen hinter Befehlen des Interpreters und zuletzt alle Codezeiger der Relokationstabelle (`code_zeiger[]`). Übersetzt wird das, solange auf die Karte
  (`lesen_nutzen()`, vom OS aus dem Lesen gerufen, auf eigenem Stapel: der des OS ist sehr klein) oder auf den Bildtakt gewartet wird (`schlafen()`). Danach muss `jit_spuelen()` kommen, ehe wieder Übersetztes läuft. Rund 13.300 Blöcke, 2,6 MB, dann ist nichts mehr offen. Schluss wäre bei 15/16 des Codespeichers (`CODE_VORAUS`); bis 0.3.2 waren es drei Viertel, wodurch der Rest erst mitten im Rennen übersetzt wurde (Aussetzer bis 20 ms). Prüfbau `-DNEUIP` (mit `-DMESSEN`) nennt jeden Block, der trotzdem erst bei Bedarf entsteht.
  Es geht der Adresse nach reihum; in der Reihenfolge der Entdeckung rechnete das Rennen 2 % länger (Befehlscache). Das setzt voraus, dass das Programm seinen Code nur an den Stellen aus `src/stellen.h` ändert.
- **Übersetzer prüfen:** `-DJIT_PRUEF` lässt jeden Block erst im Interpreter, dann übersetzt laufen und vergleicht Register, gebrauchte Merker, x87 und Speicher; mit `-DPRUEF_AB=<ms>` erst ab dem Rennen. Zusätzlich lohnen Zufallsfolgen außerhalb des Spiels:
  Sie fanden zu 0.3.3 Fehler, die im Spiel nicht auffielen (Merker nach ADC/SBB auf Speicher und Teilregister, Schieben um 0, Zeiger im Zwischenregister, LOOPE/LOOPNE).
- **Doppeltes streichen** (`saeubern()`): Wertnummerierung über den fertigen Code einer Kette, vor `ordnen()`. Gestrichene Befehle sind `LUECKE`, `kuerzen()` lässt sie aus. `test/saeubern_zufall.c` prüft das am PC mit Zufallsfolgen.
- **Zeitscheiben:** Steht noch lange kein Zeitgebertakt an, läuft das Spiel 3000 statt 1000 Rücksprünge am Stück.
- **Obergrenzen, gemessen** (engste Szene, Strecke 6): Doppeltes im geradlinigen Code höchstens 1,5 %, unbegrenzter Sprungpuffer 1 %, Datencache ohne feste Zuordnung 1 %. Die Zeit verteilt sich auf viele Blöcke (die Texturschleife hat 20 %, die 40 heißesten zusammen rund zwei Drittel); große Reserven hat der Übersetzer dort nicht mehr.
- **Verworfen:** den heißen Code im Speicher zusammenrücken. Nach Häufigkeit sortiert war es langsamer, in natürlicher Reihenfolge gleich schnell; er ist mit rund 150 KB für den Befehlscache (32 KB) einfach zu groß.
- **Ton:** `plat_ton` gibt die Werte mit der Abtastrate des Spiels an die Tonstimme des Systems (`of_audio_stream_open`), die Hardware rechnet auf 48 kHz um. Laufen Spieluhr und Tonuhr auseinander, wird ein Stück zu 512 Paaren um ein Paar gedehnt oder gestaucht. Der Simulator braucht dafür `audio_stream_open` (Dienst 59) mit einstellbarem Verbrauch; ohne das läuft der Vorrat leer.
- **Kurzbefehle** (`kuerzen()`): Der fertige Code wird zuletzt auf 16-Bit-Befehle verkürzt, wo das ohne andere Register geht. Sprungziele und
  später geänderte Wörter bleiben auf 4 Byte ausgerichtet. `-DKURZ_PRUEF` liest jeden Block unabhängig zurück und vergleicht Befehle, Ziele
  und Tabellen mit der langen Fassung, `-DCODE_WORDS=110000` erzwingt dabei häufiges Leeren, `-DLANG` schaltet das Verkürzen ab.
- **Sprungtafeln:** `jmp [Byte*4+N]` im Entpacker holt die Hostadresse direkt aus `tafel[]`, ohne die Tafel des Spiels zu lesen. Das Spiel schreibt diese
  Tafeln nie um; `-DTAFEL_PRUEF` prüft es im Lauf. Ist ein Eintrag leer, geht es über `st_out` (erwartet TOP in t1) in den Hauptlauf, der ihn füllt.
- **Datencache** (64 KB je Weg, zwei Wege): Fehlzugriffe kosten im Rennen („Hoch“, Vollgas) etwa 14 % der Zeit, weit überwiegend, weil je Bild rund 550 KB
  bewegt werden. Vorabladen kann der Prozessor nicht (im os25-Kern ohne Prefetch-Befehle gebaut). Der zweite Bildpuffer des Spiels lag 128.000 Byte
  hinter dem ersten und damit auf fast denselben Cachezeilen; `spiel_vorbereiten` legt ihn auf `PUFFER`. Gegenprobe am PC: 414 Bilder aus zwei
  Rennen bytegleich.
- **Tempo:** Das Spiel wartet bei 0x412149 selbst auf seinen Bildtakt. Der Abstand je Bild steht in 0x4A37D0 (51200 je
  Sekunde): bei freier Fahrt fest 0x800 (25 Bilder/s), auf dem Streckenfilm 0x1B0000 geteilt durch das Wagentempo (etwa 12
  bis 40 Bilder/s). Der nächste Abstand zählt ab dem Ende des Wartens; wer zu langsam ist, bekommt Zeitlupe. Im Messbau
  zeigt „verlangt“ die Summe der Abstände je Sekunde: 1000 ms heißt volles Tempo.
  Die Spieluhr zählt in 5-ms-Schritten, das Spiel rundet jeden Abstand also selbst auf. Maßgeblich ist darum „zu spaet“:
  Zeit, die ein Bild nach dem ersten Uhrschritt ab dem Termin (0x4A3728) kommt.
- **Schleifen:** Rückwärtssprünge zählen `cpu.left` im Register t6 herunter. Geprüft wird am Anfang jedes Blocks, der Ziel
  eines Rückwärtssprungs ist (`b_kopf`); bedingte Sprünge gehen deshalb direkt ans Ziel. Genommene Sprünge sind teuer.
- **Stapel des Zeitgebers:** Das Spiel legt ihn auf 0x4CEAE3. Unausgerichtete Zugriffe fängt auf dem Pocket der Kernel ab,
  das kostete etwa 5 % der Rechenzeit; `spiel_vorbereiten` rückt ihn auf 0x4CEAE0.
- **Bild ohne Kopie** (`bild.offen` in `src/spiel.c`): Im Rennen liest die Grafikeinheit das fertige Bild direkt aus dem Puffer des Spiels. Bevor
  das Spiel ihn wieder beschreibt (Haken 8), wartet `bild_fest()` auf sie, und der Entpacker bekommt statt seiner einen dritten Puffer (`bild_tauschen`, Haken 7), auf den nur gewartet wird, falls sogar das vorletzte Bild noch gelesen wird; ein noch nicht gezeigtes Bild wird dann doch kopiert. Die Anzeigeleiste darunter (`bild.s2`) läuft ebenso.
  Wie lange die Grafikeinheit braucht, weiß der Simulator nicht: `-DGPU_US=7000` nimmt 7 ms an. Seit dem dritten Puffer ist es für das Tempo gleich (0, 7 und 12 ms gemessen). `-DBILD_PRUEF` meldet, wenn jemand den Puffer zu früh beschreibt (0.1.5: etwa 2.300 Bilder, 0.1.6 mit Leiste etwa 2.800, keins).
- **Aufholen** (Haken 9): Kommt ein Bild bis zu 240 ms (`KONTO`, bis 0.2.10 80 ms) zu spät, zählt der nächste Abstand ab dem Termin statt ab jetzt. „zu spaet“ zeigt seither nur noch,
  was nicht mehr aufgeholt wird.
- **Kein Auslassen:** Das Spiel zeigt jedes Bild und wird bei Überlast langsamer. Das bleibt so (Entscheidung vom 24.12.2026; die Testfassung 0.1.7 ließ einzelne Bilder aus).
- **Grafikeinheit:** Eine Quelle darf höchstens 512 Punkte breit sein; Zeilen mit 640 gehen in zwei Stücken.
- **Warten auf eine Taste** (INT 16h/0, INT 21h/7 und 8) muss in den Hauptlauf zurück (`hw_warten`), sonst kommt nie
  eine Taste an.
- **Maus:** Das Spiel beachtet Mausknöpfe erst, wenn sich die Maus auf dem Bildschirm einmal bewegt hat. `eingabe` rückt den
  Zeiger darum beim Drücken einen Punkt hin und beim Loslassen zurück.
- **Ja/Nein-Fragen:** Wartet das Spiel in einem seiner beiden Rückfragefenster auf eine Taste (`spiel_wartet`), schickt A den Buchstaben für „Ja“ statt eines Klicks; B schickt wie sonst Esc, das gilt als „Nein“. Den Buchstaben für „Ja“ (J, Y, O) liest `spiel_ja` aus dem Programm (deutsche Fassung 0x474E77).
- **Sprachfassungen:** Die `M.EXE` der deutschen, englischen und französischen GOG-Fassung hat denselben Code mit denselben Adressen; anders sind nur zehn Bytes
  in Konstanten und die Lage der Daten. Oberhalb von 0x4800B0 liegen sie englisch 0x6A0, französisch 0x10 Byte tiefer als deutsch. Adressen im Quelltext
  sind die deutschen, `D()` rechnet um; `spiel_vorbereiten` erkennt die Fassung an Länge und Prüfsumme der Datei. Im Textbereich darunter gibt es
  keinen festen Abstand, die zwei nötigen Adressen stehen einzeln in der Tabelle.
- **Auswahl beim Start:** Je Sprache ein Eintrag (`MegaRace 2 (…).json`) mit eigenen Dateien und eigener Sicherung `megarace2-XX.sav`. Das OS kennt nur die Dateien
  des gewählten Eintrags, `oeffnen()` in `pocket/main.c` probiert die Namen durch.
- **Soundkarte:** Die drei Fassungen bringen verschiedene `DIG.INI` mit; der Core gibt stattdessen immer Sound Blaster 16 vor.
- **Namensfeld** (seit 0.3.2): Das Lade- und Speichermenü und das Speichern einer Wiedergabe fragen je Bild über dieselbe Stelle nach Zeichen (INT 21 AH=0B, Rücksprung 0x4311AD). `spiel_fragt` merkt sich den Zeitpunkt; nur in den 300 ms danach und nicht während einer Rückfrage gelten L/R/A/B als Buchstabenwahl (`spiel_name`; A nur mit dem Zeiger auf dem gewählten Namen, B in der ganzen Liste, s. `spiel_name_zeiger`). Den letzten Buchstaben wechselt der Core im Feld selbst (0x8EE018), neue schickt er als Taste, damit das Spiel Länge und Breite prüft.
  Den Vorgabenamen liest er über den Zeiger 4 Byte vor dem Buchstaben für „Ja“ (in allen drei Fassungen gleich). Am PC: `NAME="ms:was"` mit -1/1 wechseln, 2 anhängen, 0 löschen. Das Laden einer Wiedergabe hat eine eigene Abfrage ohne Namensfeld.
  Seit 1.0.0 übernimmt die Eingabetaste (Select) bei den Spielständen den Namen in Liste und Datei (`umbenennen`); das Spiel selbst beachtet sie dort nicht, bei Wiedergaben speichert es damit.
- **Tastatur und Maus am Dock** (seit 0.3.5): Das OS liest sie aus Platz 3 und 4 des Pocket. `src/tastatur.c` macht aus den HID-Nummern Scancodes (die braucht das Rennen) und dazu das Zeichen für den BIOS-Puffer, nach der Belegung zur Sprache des Spiels.
  Die Maus zählt zu `maus_dx`/`maus_dy`; das Tempo steht in Bit 20 und 21 der Einstellung. Prüfen: am PC `HID="ms:Nummer:an,..."` (hex, ab e0 Umschalttasten), im Simulator `usb.txt` im Bau mit `-DKNOEPFE`.
- **Analogizer** (seit 0.3.5): steckt im Bitstream (`INCLUDE_ANALOGIZER`); nötig waren nur die Einträge in `interact.json` (Register 0xF7000000). Ist er an, stellt `umschalten` auf 480 Zeilen, weil 400 nicht glatt auf 240 je Halbbild aufgehen.
  „Video H/V Offset“ aus der SDK-Vorlage fehlen, weil `core_top.v` die Werte nicht auswertet; die Spielerwahl braucht hier niemand. „Y/C PAL“ stellt die Hardware fest auf 630 Zeilen, das passt nur zu 576i.
- **Speichern** geht nur bei laufender Meisterschaft (0x475CD0 ungleich 0).
- **Sicherung** (`pocket/sichern.c`, seit 0.2.16): Am Gerät fehlte der Spielstand nach einem Start, obwohl die Datei auf der Karte heil war; die Ursache ist nicht bewiesen. In Frage kommen nach den
  OS-Quellen: Das OS wartet beim Start nur begrenzt darauf, dass der Pocket die Sicherung in den Speicherbereich gelegt hat, und es merkt sich eine einmal falsch gelesene Dateigröße für die ganze Sitzung.
  Darum: laden und prüfen, nach 0,5 s im Wechsel auch über `of_file_read_async` selbst von der Karte, höchstens 8 s; danach noch einmal, wenn das Spiel `GAME.SAV` öffnet, und vor jedem Sichern. Solange eine vorhandene Sicherung nicht gelesen ist, wird nicht darüber geschrieben (`fehlt`), außer sie ist auf der Karte lesbar, aber beschädigt, oder nach `NACHHOLEN` Anläufen. Unsere Voreinstellung der `GAME.CFG` weicht einer später doch noch gelesenen (`vorgabe`). Kennt das OS keine Datei, wird genau einmal auf der Karte nachgesehen. Geschriebenes wird zurückgelesen und
  bei Misserfolg alle 2 s wiederholt. Prüfbauten: `-DSAV_FEHL=n` (die ersten n Ladeversuche misslingen; 9999 = nur der Weg über die Karte), `-DKARTE_FEHL=n`, `-DSAV_SCHREIBFEHL=n`.
- **Vorgabe:** `platte_vorgabe` schaltet beim ersten Start nur „Transfer auf Festplatte“ aus (`GAME.CFG` 0x31), danach gilt die Sicherung. Die Grafikstufe (0x4D, 0 = „Hoch“) bleibt wie vom Spiel vorgegeben; bis 0.3.1 stellte der Core „Niedrig“ ein.

## Stand der Prüfung

Alles hier stammt aus dem Simulator oder vom PC, wenn nichts anderes dabeisteht.

- Übersetzer gegen Interpreter: je 80.000 Blöcke auf neun Ständen (beide Grafikstufen, Rennen und Demo-Modus), Englisch und Französisch auf zwei Strecken. Einzige Abweichung ist der Hilfsübertrag (AF)
  in einem abgelegten Flagwort, der nach XOR ohnehin undefiniert ist. Segmentbefehle und direkt verkettete Sprünge vergleicht der Prüfbau nicht; sie sind nur durch die Läufe geprüft.
- Im Voraus entpackte Bilder gegen eigenes Entpacken des Spiels: alle sichtbaren Zeilen gleich. Puffer und Sprungtafeln ohne Befund.
- Sicherung: Laden mit künstlichen Lesefehlern, beschädigter, leerer und abgeschnittener Datei, Schreibfehler.
- Tempo „Hoch“ (0.2.17, Demo-Modus, je 75 s, 90 MHz, `-DSD_US=12000 -DGPU_US=7000`): Verzug auf den Strecken 1 bis 6 0,0 / 0,3 / 0,0 / 1,6 / 0,0 / 0,0 %, 24,7 / 23,9 / 24,2 / 23,8 / 23,7 / 22,1 Bilder/s.
- Am Pocket gespielt: alle drei Läufe der ersten Strecke in „Hoch“ (0.2.13).

## Offen

- Ganze Meisterschaft
- Tonunterbrechungen beim Laden von der Karte
- Plätze benennen (braucht eine Tastatur)

## Slots in data.json

openfpgaOS behandelt die Ids 8 und 9 als Sicherungen und schreibt deren Größe je nach FPGA-Abbild an einen festen Platz:
Slot 10 muss der zehnte Eintrag sein (Platz 9), und die Einträge davor brauchen eine vorhandene Datei. Sonst legt der
Pocket die Sicherungsdatei nicht an; im Gerät scheint sie trotzdem zu bestehen, bis der Strom weg ist. `qsim` bildet das nicht nach.
