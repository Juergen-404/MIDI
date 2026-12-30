# Touch-Tastatur mit MIDI über WLAN

Zwölf Touch-Tasten (Adafruit 1982, MPR121) an einem Raspberry Pi Pico W. Der Pico baut ein eigenes WLAN auf, in das sich ein Laptop mit Musikprogramm einwählt. Den Strom liefert eine Powerbank an der USB-Buchse.

**Stand:** Tasten, Access Point und MIDI-Übertragung funktionieren auf echter Hardware mit rtpMIDI unter Windows 11. Die Tastenreihenfolge ist nach einer Messung korrigiert, aber noch nicht erneut auf dem Pico geprüft. Bei dieser Messung reagierte Taste 11 (Sensoreingang 11) nicht.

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
4. Im Ordner `touch-tastatur/touch_tastatur` die Datei `wlan_zugang.beispiel.h` als `wlan_zugang.h` kopieren und ausfüllen (siehe [Betriebsart](#betriebsart-wählen)). Diese Datei wird nicht nach GitHub übertragen.
5. Sketch per USB hochladen. Danach genügt die Powerbank.

Scheitert das Hochladen mit „No drive to deploy“: BOOTSEL gedrückt halten, USB einstecken und erneut hochladen. Das USB-Kabel muss Datenleitungen haben.

## Betriebsart wählen

In `wlan_zugang.h` legt `WLAN_ACCESS_POINT` fest, wie der Pico ins Netz kommt:

| Wert | Betriebsart | Nötige Einträge |
|---|---|---|
| `1` | Der Pico baut ein eigenes WLAN auf (Access Point) | `AP_NAME`, `AP_PASSWORT` (mindestens 8 Zeichen) |
| `0` | Der Pico verbindet sich mit einem vorhandenen WLAN, nur 2,4 GHz | `WLAN_NAME`, `WLAN_PASSWORT` |

Im Access-Point-Betrieb hat der Pico immer die Adresse **192.168.42.1**, der Laptop bekommt seine automatisch. Dabei gilt:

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

Danach im Musikprogramm die Netzwerk-Sitzung als MIDI-Eingang wählen. Erscheint die Tastatur nicht im Verzeichnis, lässt sie sich von Hand mit ihrer IP-Adresse und Port 5004 eintragen. Im Access-Point-Betrieb ist das 192.168.42.1, sonst zeigt sie der serielle Monitor beim Start. Eventuell muss die Firewall des PCs das Programm zulassen.

## Bedienung

| LED | Bedeutung |
|---|---|
| blinkt schnell | Sensor nicht gefunden, Verdrahtung prüfen |
| blinkt langsam | wartet auf WLAN oder auf die Verbindung vom PC |
| leuchtet | verbunden, geht beim Berühren einer Taste aus |

- Die Tasten spielen F4 bis E5 auf MIDI-Kanal 1. Kanal, Anschlagstärke und Empfindlichkeit stehen oben im Sketch.
- Beim Einschalten keine Taste berühren, weil sich der Sensor dann kalibriert.
- Bricht das WLAN ab, verbindet sich die Tastatur von selbst neu.
- WLAN-Pakete können verloren gehen. Damit kein Ton hängen bleibt, sendet die Tastatur jedes Note Off nach 0,1 Sekunden noch einmal.

## Tastenzuordnung

Die Lötverbindungen zwischen Tasten und Sensor sind vertauscht. Die Tabelle `NOTES` im Sketch gleicht das aus, sodass die Tasten von links nach rechts in Halbtonschritten von F4 bis E5 spielen:

| Taste von links | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Sensoreingang | 0 | 9 | 2 | 1 | 6 | 5 | 7 | 8 | 3 | 4 | 11 | 10 |
| MIDI-Note | 65 | 66 | 67 | 68 | 69 | 70 | 71 | 72 | 73 | 74 | 75 | 76 |
| Ton | F | Fis | G | Gis | A | B | H | C | Cis | D | Dis | E |

Die Tabelle im Sketch ist nach Sensoreingang sortiert, nicht nach Tastenposition.

## Früheres Testgerät

Der Ordner [`midi-testgeraet`](midi-testgeraet) enthält einen kleinen Klangerzeuger mit MIDI-In über DIN und USB, samt Erklärung von Orgelklang und Ausgangsspektrum. Für die Tastatur wird er nicht mehr gebraucht.
