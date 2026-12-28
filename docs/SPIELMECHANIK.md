# MegaRace II: Spielmechanik

[English](GAME_MECHANICS.md) · **Deutsch**

**Grundlage:** Untersucht wurde das Programm der deutschen GOG-Fassung 1.01. Mit **(gemessen)** markierte Angaben wurden zusätzlich in laufenden Rennen am PC überprüft. Alle übrigen Angaben stammen aus der Untersuchung des Programms und sind nicht nachgespielt. Vermutungen sind als solche gekennzeichnet.

## Das Wichtigste in Kürze

- **Alle 14 Wagen sind gleich schnell** und beschleunigen und bremsen gleich. Mph, Motor und Kraftstoff im Laden sind reiner Text. Es gibt keinen Tank.
- Die Wagen unterscheiden sich nur in **Lenkung und Haftung**, und dafür gibt es bloß drei Fahrwerke.
- **Gegner dürfen 10 % schneller fahren als der Spieler.** Verfolger nutzen das aus, Führende bremsen sich dagegen.
- Normale Gegner schießen erst auf den Spieler, **wenn es zwischen beiden Wagen Schaden gegeben hat**. Dafür reicht ein Rempler.
- Der **Schutzschild für 1.500 $** schluckt so viel wie eine Vollreparatur für 10.816 $. Er ist der beste Kauf im Spiel.
- **Wände kosten keine Energie**, nur Waffentreffer und Zusammenstöße mit anderen Wagen.
- Cheats gibt es im Original nur als **Startparameter**.

## 1. Was die Angaben im Laden bedeuten

### Höchstgeschwindigkeit

Das Spiel rechnet mit eigenen Einheiten, nicht mit mph. Die Grenze hängt nicht vom Wagen ab:

| Wer | Grenze | Verhältnis |
|---|---:|---:|
| Spieler, jeder Wagen (gemessen) | 1036 | 100 % |
| Gegner (gemessen) | 1140 | 110 % |
| Gegner mit Eigenheit „Aufholer“ (gemessen) | Ziel 1290 | 125 % |
| Spieler mit Startparameter `speed` (gemessen) | 1382 | 133 % |
| Rückwärts, alle | 691 | 67 % |

Der Vipper mit „125 mph“ fährt also genauso schnell wie der BenHur 2000 mit „116 mph“.

### Motor

Ohne Wirkung. Gas, Ausrollen und Bremse haben bei allen Fahrwerken dieselben Werte (400, 200 und 500). Das Höchsttempo ist aus dem Stand nach rund 2,6 Sekunden erreicht (aus der gemessenen Beschleunigung von etwa 400 je Sekunde).

### Kraftstoff

Ohne Wirkung. Es gibt weder Tank noch Verbrauch, und die Fahrphysik fragt den Kraftstoff nirgends ab. „Guacamole“ und „Eistee mit Milch“ sind Scherze.

### Was sich wirklich unterscheidet: das Fahrwerk

| Fahrwerk | Wagen | Größter Lenkeinschlag | Lenkt ein | Haftung seitlich | Haftung längs |
|---|---|---:|---:|---:|---:|
| **1, ausgewogen** | Thunder V, Strata VII, MyWay, Condor, Flyzz | 6144 | 11520 | 1500 | 1910 |
| **2, griffig** | Vipper, CoCoon, Traction XII, Flyzz II, Blatt 96 | 7168 | 10368 | 1540 | 1950 |
| **3, nervös** | Astra B, BenHur 2000, Futura IV, TonnCar | 5120 | 12800 | 1420 | 1820 |

- **Fahrwerk 2** lenkt am weitesten ein und rutscht am spätesten, reagiert aber etwas träger. Auf dem Papier ist es das beste.
- **Fahrwerk 3** reagiert am schnellsten, lenkt aber am wenigsten weit ein und rutscht am frühesten.
- Die Unterschiede bei der Haftung sind klein, etwa 8 % zwischen bestem und schlechtestem Wert.

Das Fahrwerk wird einfach reihum vergeben. Mit Preis oder Beschreibung hat es nichts zu tun.

### Welcher Wagen lohnt sich?

| Preis | Wagen |
|---:|---|
| 20.000 $ | Thunder V, **Vipper**, Astra B (die drei Startwagen) |
| 25.500 $ | Condor |
| 26.000 $ | BenHur 2000, Blatt 96 |
| 26.750 $ | TonnCar |
| 27.000 $ | Strata VII |
| 27.300 $ | Flyzz II |
| 27.500 $ | Flyzz |
| 28.000 $ | CoCoon |
| 29.000 $ | Traction XII |
| 30.000 $ | MyWay |
| 30.100 $ | Futura IV |

**Empfehlung: von Anfang an der Vipper.** Er hat schon Fahrwerk 2, und kein teurerer Wagen fährt besser. Ein Wechsel lohnt nur wegen des Aussehens. Der alte Wagen wird nicht in Zahlung genommen, der neue kommt aber mit voller Energie.

### Rutschen kostet nur den Spieler Tempo

Rutscht der Wagen des Spielers, verliert er Geschwindigkeit, und Gas und Bremse greifen vorübergehend schwächer. Bei Gegnern ist beides abgeschaltet, und ihre Räder haften nach eigenen, großzügigeren Grenzen. Sauberes Fahren bringt deshalb mehr als jeder Wagenkauf.

## 2. Rubber Banding

Rubber Banding ist vorhanden und wirkt in beide Richtungen. Jeder Gegner bekommt laufend ein Zieltempo, das von seiner Lage zum Spieler abhängt. Abstände zählt das Spiel in Streckensegmenten. Beim Start stehen die Wagen etwa 5 Segmente auseinander.

### Gegner hinter dem Spieler

- **Weit hinten:** Der Gegner zielt auf 1140, also 10 % mehr als das Höchsttempo des Spielers. Auf der Geraden lässt er sich nicht abschütteln.
- **Nah dran:** Er nimmt auf 1036 zurück. Bei höchstens 4 Segmenten Abstand übernimmt er das aktuelle Tempo des Spielers und bleibt dicht hinter ihm.
- **Ausnahme:** Liegt der Spieler unter den ersten drei, zielen die Wagen auf den letzten beiden Plätzen nur auf 1036. Sie holen dann nicht mehr auf.

In der Messung führte der Spieler: Die Plätze 2 bis 6 hatten genau 1140 als Ziel, die Plätze 7 und 8 genau 1036.

**Wie nah ist „nah“?** Das hängt von Strecke und Platz ab. Als Führender im ersten Lauf ist die Grenze:

| Strecke | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|
| Segmente | 6 | 5 | 4 | 3 | 2 | 1 |

Mit jeder Strecke bleiben die Verfolger also länger auf vollem Tempo. Das ist der wichtigste Teil des steigenden Schwierigkeitsgrads. Je weiter hinten der Spieler liegt, desto kleiner wird die Grenze.

### Gegner vor dem Spieler

- Grundziel ist das Höchsttempo des Spielers, 1036.
- Bei mehr als 20 Segmenten Vorsprung sinkt das Ziel um **1 je Segment**.
- Vom Unterschied zu 1036 wird am Ende die Hälfte gestrichen. 200 Segmente Vorsprung kosten den Gegner deshalb rund 100, also etwa 10 %.
- Schneller als 1036 fährt ein vorausfahrender Gegner normalerweise nicht.

Beispiel aus der Messung bei stehendem Spieler: Mit 70 Segmenten Vorsprung hatte der Führende 960 als Ziel, mit 190 noch 910, mit 1.000 nur noch 830.

### Feinheiten

- Kurven, Ausweichmanöver, Hindernisse und dichtes Auffahren senken das Zieltempo zusätzlich.
- Weiter hinten Platzierte bekommen einen kleinen Zuschlag, 8 je Platz.
- Ein Rückstand wird also gegen gebremste Gegner aufgeholt, ein Vorsprung gegen ungebremste verteidigt.

## 3. Verhalten der KI

### Lenken und Spurwahl

- Jeder Gegner bewertet laufend, was links und rechts von ihm liegt: Wagen, Raketen, Minen, Hindernisse. Er weicht auf die Seite mit weniger Gefahr aus.
- An Weichen gilt das auch für die Abzweigung. Die KI berücksichtigt dabei gezielt den Weg des Spielers.
- Im Finale gibt es keine Waffen. Die Gegner orientieren sich dort vor allem an der Spur der Wagen in der Nähe.

### Eigenheiten je Strecke

Einzelne Gegner haben eine Sonderrolle. Sie hängt am Startplatz, nicht am Wagenmodell. „Gegner 1“ steht beim Start des ersten Laufs unmittelbar beim Spieler. Im Finale sind alle Eigenheiten abgeschaltet.

| Strecke | Gegner 1 | Gegner 2 | Gegner 3 |
|---|---|---|---|
| 1 Schmiede | Aufholer | – | – |
| 2 Tibet | Blockierer | Aufholer | – |
| 3 E-Terrestrial | Rückwärtsfahrer | Verfolger | Aufholer |
| 4 Mondbasis 9 | Blockierer und Schlangenlinien | Aufholer | – |
| 5 Bayou | Rückwärtsfahrer | Spurkreuzer | Blockierer |
| 6 Bronx | Aufholer und Verfolger | Blockierer | – |

- **Aufholer:** jagt von hinten mit 1290 heran, ohne Obergrenze. Beim Spieler angekommen, fährt er normal.
- **Blockierer:** fährt dicht vor dem Spieler und übernimmt dessen Spur, um das Überholen zu verhindern.
- **Schlangenlinien:** pendelt 2 bis 15 Segmente vor dem Spieler hin und her.
- **Spurkreuzer:** setzt sich mit etwas Abstand vor dem Spieler auf dessen Linie.
- **Rückwärtsfahrer:** legt auf Geraden 7 bis 12 Segmente vor dem Spieler plötzlich den Rückwärtsgang ein.
- **Verfolger:** hängt sich 2 bis 6 Segmente hinter den Spieler und ahmt ihn nach.

**Der Geisterfahrer:** Im ersten Lauf kann der Letztplatzierte umdrehen und dem Spieler entgegenkommen. Bedingung ist, dass sein Schild durchschossen ist, er noch mindestens 30 % Energie und keine Eigenheit hat. Dass damit eine Art Rache gemeint ist, ist eine Vermutung.

### Groll: Wann Gegner schießen

Jeder Wagen führt ein Konto über jeden anderen. Bei jedem Treffer und Zusammenstoß steigen **beide** Konten, das des Opfers etwas stärker. Wird ein Wagen zerstört, wird das Konto gegen ihn gelöscht.

- **Ohne Groll schießt ein normaler Gegner nicht.** Wer ohne Rempler durchkommt, wird meist in Ruhe gelassen.
- Ein einziger Zusammenstoß genügt, damit kleine Raketen freigegeben sind.
- Groll macht den Gegner auch etwas schneller.
- Die KI greift nur den **nächstgelegenen** Wagen an, frühestens ab 5 Segmenten Abstand, und prüft ihre Zielgenauigkeit vorher. Gegner beschießen sich so auch untereinander (gemessen).

| Waffe der Gegner | Reichweite | Wann |
|---|---|---|
| Kleine Rakete | 30 Segmente | bei Groll; nicht mehr, wenn das Ziel unter etwa 8 % Energie hat |
| Mittlere Rakete | 100 Segmente | gegen andere Gegner; gegen den Spieler nur in der Bronx |
| Große Rakete | 150 Segmente | erst ab der zweiten Runde, bei Groll und wenn das Ziel fast auf gleicher Linie fährt |
| Mine | nach hinten, ab 10 Segmenten | bei deutlichem Groll |
| Öl | nach hinten | bei Groll, bevorzugt in Kurven |

**Sonderfall Bronx:** Gegner 1 hat dort von Beginn an einen festen, sehr hohen Groll nur gegen den Spieler. Er schießt ohne Anlass, auch mit mittleren Raketen. Liegt er vorn, bremst er stark ab und wartet auf den Spieler. Er ist praktisch der Endgegner.

## 4. Energie, Schild und Waffen

Energie und Schild haben je 256 Punkte. Schaden trifft erst den Schild, der Rest geht auf die Energie. Ein angeschlagener Wagen fährt nicht langsamer. Bei null ist er zerstört.

| Treffer | Schaden | Treffer bis zur Zerstörung ohne / mit vollem Schild |
|---|---:|---:|
| Kard (klein) | 10 (4 %) | 25 / 50 |
| Boomer (mittel) | 26 (10 %) | 10 / 20 |
| Hi-Trax (groß) | 65 (25 %) | 4 / 8 |
| Mine | 26 (10 %) | 10 / 20 |
| Öl | 0 | dreht den Wagen nur |
| Zusammenstoß | höchstens 1 bis 2 | – |
| Wand | 0 | – |

- **Die Mine wird im Laden als „Schaden: Hoch“ verkauft, richtet aber nur mittleren Schaden an.**
- **Öl** bringt einen Wagen etwa eine Sekunde ins Schleudern. Laut Laden liegt es zwei Runden. Tatsächlich verschwindet es nach 3.000 Bildern, also rund zwei Minuten.
- **Nur die Hi-Trax lenkt nach.** Sie folgt allerdings der Mitte der Strecke und nicht gezielt einem Gegner.
- Raketen sind umso schneller, je kleiner sie sind: Kard vor Boomer vor Hi-Trax.

**Gegner beginnen jedes Rennen voll aufgefrischt** (Energie und Schild gemessen). Jeder hat 20 kleine, 8 mittlere und 4 große Raketen, 6 Minen und 2 Öl. Energie, Schild und Munition des Spielers werden dagegen von Rennen zu Rennen mitgenommen.

## 5. Geld und Laden

### Einnahmen

Die Hälfte der Punkte wird als Geld ausgezahlt, im Finale nur für den Sieg.

| Platz | Lauf 1 | Lauf 2 | Lauf 3 |
|---:|---:|---:|---:|
| 1 | 5.000 $ | 8.000 $ | 6.000 $ |
| 2 | 3.000 $ | 5.501 $ | – |
| 3 | 2.500 $ | 4.501 $ | – |
| 4 | 2.000 $ | 3.502 $ | – |
| 5 | 1.500 $ | 2.502 $ | ausgeschieden |
| 6 | 1.000 $ | 1.503 $ | ausgeschieden |
| 7 | 500 $ | 1.003 $ | ausgeschieden |

Pro Strecke sind also höchstens 19.000 $ möglich, dazu die Preise hinter den Türen.

### Preise

| Ware | Preis | Verkauf | Enthalten | Höchstens | Einzelschuss |
|---|---:|---:|---:|---:|---:|
| TRax L9 (Hi-Trax, groß) | 2.000 $ | 1.000 $ | 4 | 10 | 500 $ |
| TRax L6 (Boomer, mittel) | 1.500 $ | 750 $ | 10 | 20 | 375 $ |
| TRax L3 (Kard, klein) | 1.000 $ | 500 $ | 12 | 25 | 250 $ |
| Minenwerfer | 1.000 $ | 500 $ | 4 | 10 | 200 $ |
| Ölwerfer | 1.000 $ | 500 $ | 4 | 10 | 200 $ |
| Schutzschild | 1.500 $ | 750 $ | 256 Punkte | – | – |
| Reparatur | 169 $ | – | 4 Punkte | 256 | – |

Das Startgeld beträgt 25.000 $. Nach dem ersten Wagen bleiben 5.000 $ (gemessen). An Bord sind schon 12 kleine und 20 mittlere Raketen und 2 Minen, aber kein Schild.

### Spartricks

1. **Schild statt Reparatur.** Ein Punkt Schutz kostet als Schild rund 6 $, als Reparatur rund 42 $. Eine Reparatur lohnt sich nur im nötigen Umfang.
2. **Werfer verkaufen und neu kaufen statt Munition nachkaufen.** Der Verkaufspreis hängt nicht davon ab, wie voll der Werfer ist:

   | Werfer | Neu durch Tausch | Gleiche Menge einzeln |
   |---|---:|---:|
   | L9 (4 Schuss) | 1.000 $ | 2.000 $ |
   | L6 (10 Schuss) | 750 $ | 3.750 $ |
   | L3 (12 Schuss) | 500 $ | 3.000 $ |
   | Minen oder Öl (4 Schuss) | 500 $ | 800 $ |

   Restmunition geht dabei verloren. Der Tausch lohnt sich deshalb erst, wenn der Werfer fast leer ist.
3. **Angeschlagenen Schild tauschen.** Auch er bringt immer 750 $. Ein frischer kostet so nur 750 $.
4. **Vor dem Finale keine Waffen kaufen.** Dort sind sie gesperrt. Der Schild wirkt weiterhin.

Die Tricks 2 und 3 ergeben sich aus den Preisen im Programm. Im Laden durchgespielt wurden sie nicht.

## 6. Ablauf der Meisterschaft

| Lauf | Wagen | Runden | Waffen | Zum Weiterkommen nötig |
|---|---:|---:|---|---|
| 1 | 8 | 5 | ja | jeder Platz außer dem letzten |
| 2 | 7 | 5 | ja | Platz 1 bis 4 nach **Punkten aus Lauf 1 und 2 zusammen** |
| 3 | 4 | 3 | nein | nur der Sieg |

- Wagenzahl und Rundenzahl von Lauf 1 und 3 sind gemessen.
- Wird der eigene Wagen zerstört, endet die Meisterschaft, unabhängig von der Platzierung.
- Lauf 2 bringt mehr Punkte (16.001 für den Sieg statt 10.000). Ein schwacher erster Lauf lässt sich also ausgleichen.
- Die Gegnermodelle werden zu Beginn ausgelost. Auf ihre Stärke hat das kaum Einfluss.

## 7. Cheats

Tastenkombinationen während des Rennens oder geheime Spielernamen wurden nicht gefunden. Die PC-Fassung kennt aber Startparameter, zum Beispiel `M.EXE cheat money`. Die Schreibweise in der Tabelle ist einzuhalten.

| Parameter | Wirkung |
|---|---|
| `money` | Startgeld 99.999 $ statt 25.000 $ (gemessen) |
| `speed` | Höchsttempo des Spielers 1382 statt 1036, schneller als jeder normale Gegner (gemessen) |
| `map` | blendet im Rennen oben rechts eine Streckenkarte mit den Wagen ein (gemessen) |
| `cheat` | Streckenauswahl vor einem Rennen; ein abgebrochenes Rennen wird mit dem aktuellen Platz gewertet, statt die Meisterschaft zu beenden. Auf dem letzten Platz endet sie trotzdem |
| `nblaps 2` | soll die Rundenzahl festlegen, **ist aber wirkungslos**: Der Rennbeginn setzt immer 5 oder 3 Runden (gemessen) |
| `debug` | Zusatzanzeigen und Tasten der Entwickler; ohne Tastendruck ist nichts zu sehen (gemessen). Taste O schaltet einen Bearbeitungsmodus ein, in dem Treffer nicht zählen, I schaltet ihn aus |
| `NOLANCE` | soll die Lance-Boyle-Videos weglassen, muss an erster Stelle stehen. Im Test blieb das Spiel damit am Rennbeginn stehen, der Bildschirm war schwarz (gemessen) |
| `testlance`, `testprize`, `testprice` | spielen Videos von Lance Boyle und den Preisen ab |
| `testjoy` | Joysticktest |
| `GAME` | überspringt den Vorspann |

## 8. Kuriositäten

- **Zwei Darstellungen in einem Rennen:** Ab etwa einem Drittel des Höchsttempos läuft die Strecke als vorberechneter Film, dessen Geschwindigkeit dem Tempo des Wagens folgt. Bei zu geringem Tempo oder quer stehendem Wagen wechselt das Spiel auf frei berechnete Grafik. Daher kommen die Bildwechsel nach Unfällen.
- **Geparkte Wagen:** Im Finale stehen die vier ausgeschiedenen Wagen intern weiter an der Strecke und zählen als Plätze 5 bis 8 (gemessen).
- **Widersprüche im Handbuch:** Es nennt für den zweiten Lauf mal sieben, mal sechs Wagen. Im Programm sind es sieben.

## 9. Kurze Strategie

1. Vipper kaufen, vom Rest einen Schild. Danach bleiben 3.500 $.
2. In Lauf 1 Rempler vermeiden. Dann wird wenig geschossen.
3. Nicht zu früh in Führung gehen: Den Führenden trifft die volle Aufholjagd. Mitfahren und in der letzten Runde überholen ist sicherer.
4. Beim Nachkauf einzelner Schüsse bringt die Hi-Trax am meisten Schaden je Dollar, die Kard am wenigsten. Beim Werfertausch liegt die Boomer vorn.
5. In Lauf 2 zählt die Punktesumme. Nach einem Sieg in Lauf 1 genügt ein ordentlicher Platz.
6. Im Finale zählt nur sauberes Fahren, denn Rutschen kostet nur den Spieler Tempo, nicht die Gegner.
7. In der Bronx Gegner 1 früh ausschalten oder Abstand halten.
