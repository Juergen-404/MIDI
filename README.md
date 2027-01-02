# Touch-Tastatur mit MIDI über WLAN

Zwölf Touch-Tasten (Adafruit 1982, MPR121) an einem Raspberry Pi Pico W. Der Pico baut ein eigenes WLAN auf, in das sich ein Laptop mit Musikprogramm einwählt. Den Strom liefert eine Powerbank an der USB-Buchse.

**Stand:** Alle zwölf Tasten, ihre Reihenfolge, Access Point und MIDI-Übertragung funktionieren auf echter Hardware stabil mit rtpMIDI unter Windows 11. Kompiliert und am PC simuliert, aber noch nicht auf dem Pico erprobt sind Kill-Switch, Oktavwahl, Oktavanzeige und der Eingang für ein USB-Keyboard.

## Aufbau

![Schaltplan Touch-Tastatur](touch-tastatur/schaltplan.png)

| Teil | Hinweis |
|---|---|
| Raspberry Pi Pico W | der Pico ohne W hat kein WLAN |
| Adafruit 1982 (MPR121) | an 3,3 V anschließen, nicht an 5 V |
| 12 Tastenflächen | leitfähig, mit kurzen Leitungen |
| Kippschalter (Ein/Aus) | Kill-Switch für die Touch-Tasten |
| 5 LEDs: 2 × rot, 2 × gelb, 1 × grün | Oktavanzeige; keine blauen oder weißen, sie brauchen zu viel Spannung |
| 5 Widerstände 1 kΩ | je einer pro LED |
| Powerbank mit USB-Kabel | siehe unten |

**Powerbank:** Viele Powerbanks schalten bei kleinem Strom nach kurzer Zeit ab. Der Pico W braucht mit WLAN nur einige zehn Milliampere, das kann zu wenig sein. Geeignet sind Modelle mit Dauerbetrieb oder Kleinstrom-Modus („Low Current“, „Trickle Charge“).

**WLAN-Antenne:** Sie sitzt am Ende der Platine gegenüber der USB-Buchse. Dort kein Metall, keine Kabel und keine Tastenflächen anbringen.

## Aufspielen

Eine fertige Firmware gibt es nicht, weil sie die WLAN-Zugangsdaten enthalten würde.

1. In der Arduino IDE unter „Zusätzliche Boardverwalter-URLs“ eintragen: `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. Boardpaket „Raspberry Pi Pico/RP2040/RP2350“ installieren und Board **„Raspberry Pi Pico W“** wählen. Der USB Stack bleibt auf „Pico SDK“, außer es soll ein [USB-Keyboard](#usb-keyboard-anschließen) angeschlossen werden.
3. Bibliotheken installieren: „AppleMIDI“ (lathoub), „MIDI Library“ (FortySevenEffects), „Adafruit MPR121“
4. Im Ordner `touch-tastatur/touch_tastatur` die Datei `wlan_zugang.beispiel.h` als `wlan_zugang.h` kopieren und ausfüllen (siehe [Betriebsart](#betriebsart-wählen)). Diese Datei wird nicht nach GitHub übertragen.
5. Sketch per USB hochladen. Danach genügt die Powerbank.

Scheitert das Hochladen mit „No drive to deploy“: BOOTSEL gedrückt halten, USB einstecken und erneut hochladen. Das USB-Kabel muss Datenleitungen haben.

## Betriebsart wählen

In `wlan_zugang.h` legt `WLAN_ACCESS_POINT` fest, wie der Pico ins Netz kommt:

| Wert | Betriebsart | Nötige Einträge |
|---|---|---|
| `1` | Der Pico baut ein eigenes WLAN auf (Access Point) | `AP_NAME`, `AP_PASSWORT` (mindestens 8 Zeichen) |
| `0` | Der Pico verbindet sich mit einem vorhandenen WLAN, nur 2,4 GHz | `WLAN_NAME`, `WLAN_PASSWORT` |

Im Access-Point-Betrieb hat der Pico immer die Adresse **192.168.4.1**, der Laptop bekommt seine automatisch. Dabei gilt:

- Der Laptop hat über dieses WLAN kein Internet. Windows meldet das, die Verbindung ist trotzdem in Ordnung.
- Unter Windows das Netzwerkprofil auf **„Privates Netzwerk“** stellen, sonst blockiert die Firewall eventuell rtpMIDI.
- Für das Heim-WLAN „Automatisch verbinden“ abschalten, falls Windows von selbst zurückwechselt.

## Mit dem PC verbinden

Die Tastatur nutzt RTP-MIDI (auch AppleMIDI genannt). Sie erscheint im Netz als „Touch-Tastatur“, UDP-Ports 5004 und 5005. PC und Tastatur müssen im selben Netz sein, ein Gastnetz funktioniert meist nicht.

| System | Vorgehen |
|---|---|
| Windows | [rtpMIDI](https://www.tobias-erichsen.de/software/rtpmidi.html) installieren. Unter „My Sessions“ eine Sitzung anlegen und aktivieren, unter „Directory“ die Touch-Tastatur wählen und „Connect“ klicken. |
| macOS | Audio-MIDI-Setup → MIDI-Studio → Netzwerk. Sitzung anlegen und aktivieren, die Touch-Tastatur im Verzeichnis wählen und verbinden. |
| Linux | [rtpmidid](https://github.com/davidmoreno/rtpmidid) installieren. Es stellt gefundene Geräte als ALSA-MIDI-Anschluss bereit. |

Danach im Musikprogramm die Netzwerk-Sitzung als MIDI-Eingang wählen. Erscheint die Tastatur nicht im Verzeichnis, lässt sie sich von Hand mit ihrer IP-Adresse und Port 5004 eintragen. Im Access-Point-Betrieb ist das 192.168.4.1, sonst zeigt sie der serielle Monitor beim Start. Eventuell muss die Firewall des PCs das Programm zulassen.

## Bedienung

| LED | Bedeutung |
|---|---|
| blinkt schnell | Sensor nicht gefunden, Verdrahtung prüfen |
| blinkt langsam | wartet auf WLAN oder auf die Verbindung vom PC |
| leuchtet | verbunden, geht beim Berühren einer Taste aus |

- Die Tasten spielen in der Grundeinstellung F4 bis E5 auf MIDI-Kanal 1. Kanal, Anschlagstärke und Empfindlichkeit stehen oben im Sketch.
- Beim Einschalten keine Taste berühren, weil sich der Sensor dann kalibriert.
- Bricht das WLAN ab, verbindet sich die Tastatur von selbst neu.
- WLAN-Pakete können verloren gehen. Damit kein Ton hängen bleibt, sendet die Tastatur jedes Note Off nach 0,1 Sekunden noch einmal.

### Kill-Switch

Der Kippschalter zwischen GP14 und GND schaltet die Touch-Tasten (Kanal 1) stumm, solange er geschlossen ist. Klingende Töne enden sofort. Ein USB-Keyboard auf Kanal 2 spielt weiter. Ist kein Schalter angeschlossen, sind die Tasten aktiv.

### Oktave wählen

Die Tasten sind von links nach rechts mit 0 bis 11 nummeriert.

1. **Taste 0 und Taste 11** zusammen etwa eine halbe Sekunde halten, bis alle fünf LEDs blinken.
2. Eine Taste antippen:

| Taste | 9 | 10 | 0 oder 11 | 1 | 2 |
|---|---|---|---|---|---|
| Oktave | −2 | −1 | normal | +1 | +2 |
| LED | 1, rot | 2, gelb | 3, grün | 4, gelb | 5, rot |
| Tonumfang | F2 bis E3 | F3 bis E4 | F4 bis E5 | F5 bis E6 | F6 bis E7 |

Die Wahl gilt immer bezogen auf die Grundeinstellung, nicht auf die letzte Oktave. Ohne Eingabe endet die Auswahl nach 5 Sekunden unverändert. Nach dem Einschalten ist die Grundeinstellung aktiv.

Beim Halten von Taste 0 und 11 klingen diese beiden Töne kurz an. Lautlos geht es mit geschlossenem Kill-Switch.

Die Helligkeit der Anzeige steht als `DISPLAY_BRIGHTNESS` im Sketch.

## USB-Keyboard anschließen

Ein USB-MIDI-Keyboard an der Micro-USB-Buchse des Pico wird auf **MIDI-Kanal 2** weitergegeben, zusätzlich zu den Touch-Tasten auf Kanal 1. Noten, Regler, Haltepedal, Pitch Bend und Aftertouch werden übertragen. Der Kanal, der am Keyboard eingestellt ist, spielt keine Rolle. Vorgesehen ist ein Alesis V Mini. Das Keyboard muss ohne eigenen Treiber laufen („class compliant“).

![Schaltplan mit USB-Keyboard](touch-tastatur/schaltplan-usb-keyboard.png)

Die USB-Buchse gehört in dieser Betriebsart dem Keyboard. Die Powerbank versorgt den Pico deshalb über die Stiftleiste: **+5 V an VBUS (Pin 40), GND an Pin 38**. Pin 40 ist mit der USB-Buchse verbunden und versorgt so auch das Keyboard. Benötigt werden ein OTG-Adapter (Micro-USB-Stecker auf USB-A-Buchse) und ein USB-A-Stecker mit Schraubklemmen für die Powerbank.

> **Nie Powerbank an Pin 40 und PC an der USB-Buchse gleichzeitig anschließen.** Sonst sind zwei 5-V-Quellen direkt verbunden. Vor dem Hochladen die Powerbank abziehen. Die Polung vor dem ersten Einschalten nachmessen, ein Verpolungsschutz fehlt.

Umschalten in der Arduino IDE:

1. Powerbank und Keyboard abziehen.
2. **Werkzeuge → USB Stack → „Adafruit TinyUSB Host (native)“** wählen.
3. BOOTSEL gedrückt halten, Pico an den PC stecken und hochladen. Das ist in dieser Betriebsart jedes Mal nötig.
4. Vom PC trennen, Keyboard über den OTG-Adapter anstecken, dann die Powerbank anschließen.

Der serielle Monitor funktioniert dann nicht über USB. Die Meldungen kommen stattdessen an GP0 (Pin 1, 115200 Baud) heraus und lassen sich mit einem 3,3-V-USB-Seriell-Adapter mitlesen.

## Wenn die Verbindung abbricht

Meldet rtpMIDI, die Tastatur habe „nicht auf den Verbindungswunsch reagiert“, der Reihe nach prüfen:

1. **LED am Pico aus?** Dann fehlt der Strom, die Powerbank hat vermutlich abgeschaltet.
2. **Ist der Laptop noch im WLAN „Touch-Tastatur“?** Windows wechselt gern von selbst in ein WLAN mit Internet. „Automatisch verbinden“ für das Heim-WLAN abschalten.
3. **Veraltete Einträge in rtpMIDI?** Im „Directory“ grau hinterlegte Einträge früherer Verbindungen löschen. Sie entstehen zum Beispiel beim Wechsel zwischen Heim-WLAN und Access Point und verursachten hier wiederholte Abbrüche.
4. **Adresse:** Im Access-Point-Betrieb ist es 192.168.4.1, Port 5004.

Verlässt der letzte Laptop das WLAN, beendet der Pico die MIDI-Sitzung sofort. Nach dem Einwählen genügt „Connect“ in rtpMIDI.

## Tastenzuordnung

Die Lötverbindungen zwischen Tasten und Sensor sind vertauscht. Die Tabelle `KEYS` im Sketch gleicht das aus, sodass die Tasten von links nach rechts in Halbtonschritten von F4 bis E5 spielen:

| Taste von links | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Sensoreingang | 0 | 9 | 2 | 1 | 6 | 5 | 7 | 8 | 3 | 4 | 11 | 10 |
| MIDI-Note (Oktave 0) | 65 | 66 | 67 | 68 | 69 | 70 | 71 | 72 | 73 | 74 | 75 | 76 |
| Ton | F | Fis | G | Gis | A | B | H | C | Cis | D | Dis | E |

Die Tabelle im Sketch ist nach Sensoreingang sortiert, nicht nach Tastenposition.

## Früheres Testgerät

Der Ordner [`midi-testgeraet`](midi-testgeraet) enthält einen kleinen Klangerzeuger mit MIDI-In über DIN und USB, samt Erklärung von Orgelklang und Ausgangsspektrum. Für die Tastatur wird er nicht mehr gebraucht.
