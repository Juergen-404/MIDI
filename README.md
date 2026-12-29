# Touch-Tastatur mit MIDI über WLAN

Zwölf Touch-Tasten (Adafruit 1982, MPR121) an einem Raspberry Pi Pico W. Die Noten gehen per WLAN an einen PC mit Musikprogramm. Den Strom liefert eine Powerbank an der USB-Buchse.

**Stand:** Der Sketch kompiliert. Verbindungsaufbau und Noten sind am PC mit einer nachgebildeten Gegenstelle getestet. Auf echter Hardware und mit echter PC-Software wurde noch nichts erprobt.

## Aufbau

![Schaltplan Touch-Tastatur](touch-tastatur/schaltplan.png)

| Teil | Hinweis |
|---|---|
| Raspberry Pi Pico W | der Pico ohne W hat kein WLAN |
| Adafruit 1982 (MPR121) | an 3,3 V anschließen, nicht an 5 V |
| 12 Tastenflächen | leitfähig, mit kurzen Leitungen |
| Powerbank mit USB-Kabel | siehe unten |

**Powerbank:** Viele Powerbanks schalten bei kleinem Strom nach kurzer Zeit ab. Der Pico W braucht mit WLAN nur einige zehn Milliampere, das kann zu wenig sein. Geeignet sind Modelle mit Dauerbetrieb oder Kleinstrom-Modus („Low Current“, „Trickle Charge“).

**WLAN-Antenne:** Sie sitzt am Ende der Platine gegenüber der USB-Buchse. Dort kein Metall, keine Kabel und keine Tastenflächen anbringen.

## Aufspielen

Eine fertige Firmware gibt es nicht, weil sie die WLAN-Zugangsdaten enthalten würde.

1. In der Arduino IDE unter „Zusätzliche Boardverwalter-URLs“ eintragen: `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. Boardpaket „Raspberry Pi Pico/RP2040/RP2350“ installieren und Board **„Raspberry Pi Pico W“** wählen. Der USB Stack bleibt auf „Pico SDK“.
3. Bibliotheken installieren: „AppleMIDI“ (lathoub), „MIDI Library“ (FortySevenEffects), „Adafruit MPR121“
4. Im Ordner `touch-tastatur/touch_tastatur` die Datei `wlan_zugang.beispiel.h` als `wlan_zugang.h` kopieren und WLAN-Name und Passwort eintragen. Diese Datei wird nicht nach GitHub übertragen.
5. Sketch per USB hochladen. Danach genügt die Powerbank.

Der Pico W kann nur WLAN mit **2,4 GHz**.

## Mit dem PC verbinden

Die Tastatur nutzt RTP-MIDI (auch AppleMIDI genannt). Sie erscheint im Netz als „Touch-Tastatur“, UDP-Ports 5004 und 5005. PC und Tastatur müssen im selben Netz sein, ein Gastnetz funktioniert meist nicht.

| System | Vorgehen |
|---|---|
| Windows | [rtpMIDI](https://www.tobias-erichsen.de/software/rtpmidi.html) installieren. Unter „My Sessions“ eine Sitzung anlegen und aktivieren, unter „Directory“ die Touch-Tastatur wählen und „Connect“ klicken. |
| macOS | Audio-MIDI-Setup → MIDI-Studio → Netzwerk. Sitzung anlegen und aktivieren, die Touch-Tastatur im Verzeichnis wählen und verbinden. |
| Linux | [rtpmidid](https://github.com/davidmoreno/rtpmidid) installieren. Es stellt gefundene Geräte als ALSA-MIDI-Anschluss bereit. |

Danach im Musikprogramm die Netzwerk-Sitzung als MIDI-Eingang wählen. Erscheint die Tastatur nicht im Verzeichnis, lässt sie sich von Hand mit ihrer IP-Adresse und Port 5004 eintragen. Die Adresse zeigt der serielle Monitor beim Start. Eventuell muss die Firewall des PCs das Programm zulassen.

## Bedienung

| LED | Bedeutung |
|---|---|
| blinkt schnell | Sensor nicht gefunden, Verdrahtung prüfen |
| blinkt langsam | wartet auf WLAN oder auf die Verbindung vom PC |
| leuchtet | verbunden, geht beim Berühren einer Taste aus |

- Die Tasten 0 bis 11 spielen C4 bis H4 auf MIDI-Kanal 1. Noten, Kanal, Anschlagstärke und Empfindlichkeit stehen oben im Sketch.
- Beim Einschalten keine Taste berühren, weil sich der Sensor dann kalibriert.
- Bricht das WLAN ab, verbindet sich die Tastatur von selbst neu.
- WLAN-Pakete können verloren gehen. Damit kein Ton hängen bleibt, sendet die Tastatur jedes Note Off nach 0,1 Sekunden noch einmal.

## Früheres Testgerät

Der Ordner [`midi-testgeraet`](midi-testgeraet) enthält einen kleinen Klangerzeuger mit MIDI-In über DIN und USB, samt Erklärung von Orgelklang und Ausgangsspektrum. Für die Tastatur wird er nicht mehr gebraucht.
