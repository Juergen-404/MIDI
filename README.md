# MIDI-Touch-Tastatur und Testgerät

Zwei Geräte auf Basis des Raspberry Pi Pico (RP2040), programmiert mit Arduino und TinyUSB:

| Ordner | Gerät |
|---|---|
| [`touch-tastatur`](touch-tastatur) | 12 Touch-Tasten (Adafruit 1982, MPR121) mit MIDI-Out über DIN und USB |
| [`midi-testgeraet`](midi-testgeraet) | MIDI-In über DIN und USB, analoger Ton an einer 3,5-mm-Klinkenbuchse |

**Stand:** Beide Sketche kompilieren, die Logik ist am PC getestet. Auf echter Hardware wurde noch nichts erprobt.

## Schaltpläne

### Touch-Tastatur
![Schaltplan Touch-Tastatur](touch-tastatur/schaltplan.png)

Den Sensor mit 3,3 V versorgen, nicht mit 5 V.

### MIDI-Testgerät
![Schaltplan MIDI-Testgerät](midi-testgeraet/schaltplan.png)

Der Audioausgang ist für einen Verstärkereingang gedacht, nicht für Kopfhörer oder Lautsprecher.

## Stückliste

| Gerät | Teile |
|---|---|
| Touch-Tastatur | Raspberry Pi Pico, Adafruit 1982, 33 Ω, 10 Ω, DIN-5-Buchse (180°) |
| Testgerät | Raspberry Pi Pico, H11L1, 1N4148, 220 Ω, 470 Ω, 3 × 1 kΩ, 10 kΩ, 100 nF, 22 nF, 10 nF, 10 µF Elko, DIN-5-Buchse (180°), 3,5-mm-Klinkenbuchse (stereo) |

## MIDI über USB

Beide Geräte übertragen MIDI auch über die USB-Buchse des Pico. Der RP2040 hat USB auf dem Chip, deshalb sind keine weiteren Bauteile nötig. TinyUSB meldet den Pico als normales USB-MIDI-Gerät an. Windows, macOS und Linux brauchen dafür keinen eigenen Treiber.

| Gerät | Name am PC | Über USB |
|---|---|---|
| Touch-Tastatur | Touch-Tastatur | sendet jede Note, gleichzeitig mit DIN |
| Testgerät | MIDI-Testgeraet | empfängt Noten, gleichberechtigt mit DIN |

Dasselbe Kabel liefert auch die Stromversorgung und einen seriellen Anschluss. Dort zeigt der serielle Monitor der Arduino IDE jede Nachricht im Klartext.

### Welche Verbindungen möglich sind

USB braucht immer einen Host, der die Verbindung steuert, normalerweise den PC. Beide Picos arbeiten als Geräte und lassen sich deshalb nicht direkt per USB verbinden.

| Verbindung | Möglich? |
|---|---|
| Tastatur → PC über USB | ja |
| PC → Testgerät über USB | ja |
| Tastatur → PC → Testgerät über USB | ja, wenn ein Programm am PC die Noten weiterleitet |
| Tastatur → Testgerät über DIN | ja, ohne PC |
| Tastatur → Testgerät direkt über USB | nein, der Host fehlt |

### Ausprobieren

Für einen ersten Test des Testgeräts genügt ein Pico ohne weitere Bauteile:

1. `midi_testgeraet.uf2` aufspielen und den Pico am PC angeschlossen lassen.
2. Im Musikprogramm „MIDI-Testgeraet“ als MIDI-Ausgang wählen.
3. Noten senden. Die LED blitzt bei jeder Nachricht.

Für die Tastatur wählt man im Musikprogramm „Touch-Tastatur“ als MIDI-Eingang und spielt damit ein Software-Instrument.

### Im Sketch

```cpp
Adafruit_USBD_MIDI usbMidi;                                   // USB-MIDI-Schnittstelle
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usbMidi, midiUsb);   // MIDI Library darauf aufsetzen

midiUsb.begin(MIDI_CHANNEL_OMNI);                             // in setup()
midiUsb.sendNoteOn(note, VELOCITY, MIDI_CHANNEL);             // Tastatur: Note senden
midiUsb.read();                                               // Testgerät: Nachricht empfangen
```

In der Arduino IDE muss dafür **Tools → USB Stack → Adafruit TinyUSB** eingestellt sein, sonst bricht das Kompilieren mit einem Hinweis ab.

## Wie der Orgelklang entsteht

Der Klang wird vollständig im RP2040 berechnet ([`synth.h`](midi-testgeraet/midi_testgeraet/synth.h)). Das Verfahren heißt additive Synthese: Mehrere Sinustöne werden zu einem Klang addiert, ähnlich wie bei den Zugriegeln einer elektromechanischen Orgel.

| Teilton | Orgelregister | Amplitude | Pegel | Beispiel a¹ |
|---|---|---|---|---|
| 1 (Grundton) | 8′ | 100 % | 0 dB | 440 Hz |
| 2 (Oktave) | 4′ | 50 % | −6 dB | 880 Hz |
| 4 (Doppeloktave) | 2′ | 25 % | −12 dB | 1760 Hz |

Alle Teiltöne liegen im Oktavabstand. Der Klang wird dadurch heller als ein reiner Sinus, bleibt aber klar.

![Zusammensetzung und Spektrum des Orgelklangs](midi-testgeraet/orgelklang.png)

Der Weg von der MIDI-Note zum Ton:

1. **Wellentabelle:** Beim Start wird eine Periode des Klangs mit 1024 Stützwerten berechnet und gespeichert:
   `32000 · (sin x + 0,5 · sin 2x + 0,25 · sin 4x) / 1,75`
   Die Division durch 1,75 verhindert ein Übersteuern.
2. **Tonhöhe:** Aus der MIDI-Note n folgt die Frequenz `f = 440 Hz · 2^((n − 69) / 12)`. Pitch Bend verschiebt sie um bis zu ± 2 Halbtöne.
3. **Abspielen:** Ein 32-Bit-Phasenzähler wächst je Abtastwert um `f / 50000 · 2^32`. Seine obersten 10 Bit wählen den Tabellenwert. Höhere Töne durchlaufen die Tabelle also schneller.
4. **Hüllkurve:** Der Ton schwillt mit etwa 1,3 ms Zeitkonstante an und klingt nach dem Loslassen mit etwa 80 ms aus. Das vermeidet Knackser. Solange die Taste gehalten wird, bleibt er wie bei einer Orgel gleich laut.
5. **Mischen:** Bis zu 8 Stimmen werden mit Anschlagstärke und Lautstärke (CC 7) gewichtet und addiert. Eine Stimme nutzt höchstens etwa ein Drittel der Vollaussteuerung. Wird die Summe zu groß, wird sie begrenzt, und der Klang verzerrt.
6. **Ausgabe:** Das Ergebnis steuert 50 000-mal pro Sekunde die Pulsbreite an GP15.

Die Orgel ist voreingestellt. Program Change wählt die Klangfarbe: 0 = Sinus, 1 = Dreieck, 2 = Rechteck, 3 = Orgel. Manche Programme zählen ab 1, dort ist die Orgel Nummer 4. Dreieck und Rechteck bestehen aus den ungeraden Teiltönen 1 bis 9.

## Spektrum des Audioausgangs

Die Werte in diesem Abschnitt sind **simuliert, nicht gemessen**: ein Sinus mit 1047 Hz bei voller Anschlagstärke, eine Stimme, 10 kΩ Verstärkereingang.

GP15 liefert kein Analogsignal, sondern Rechteckpulse mit 100 kHz, deren Breite dem Tonsignal folgt (PWM, 2000 Stufen). Im Spektrum liegt neben dem Ton deshalb der PWM-Träger mit seinen Vielfachen. Ein RC-Filter 2. Ordnung lässt den Ton durch und dämpft den Träger.

![Spektrum vor und nach dem Filter](midi-testgeraet/spektrum.png)

| Anteil an der Klinke | Frequenz | Pegel zum Grundton |
|---|---|---|
| PWM-Träger | 100 kHz | −20 dB |
| Seitenbänder des Trägers | 100 kHz ± 1 kHz | −32 dB |
| 2. Harmonische des Trägers | 200 kHz | −44 dB |
| Spiegelfrequenzen der Abtastung | 50 kHz ± 1 kHz | −50 dB |
| Klirren durch die PWM (k2) | 2,1 kHz | −46 dB (ca. 0,5 %) |
| Stärkster Störton im Hörbereich | 5,7 kHz | −68 dB |

Der Träger ist unhörbar und für einen normalen Verstärkereingang unkritisch. Er liegt auch dann an, wenn kein Ton gespielt wird.

### Filter

R3, R4 und C2 bilden die erste Stufe, R5 und C3 die zweite. R3 und R4 halbieren zugleich den Pegel, C4 trennt den Gleichanteil ab.

| Frequenz | Dämpfung |
|---|---|
| 5 kHz | 1,2 dB |
| 8,8 kHz | 3 dB |
| 20 kHz | 9 dB |
| 100 kHz | 31 dB |
| 200 kHz | 43 dB |

Das Filter knickt weich ab, hohe Töne werden daher etwas leiser.

### Warum 50 kHz und 100 kHz?

Die PWM-Frequenz muss ein ganzzahliges Vielfaches der Abtastrate sein. Mit den früheren Werten 44,1 kHz und 96 kHz galt ein Abtastwert mal zwei, mal drei PWM-Perioden lang. Das erzeugte Störtöne um 96 − 2 · 44,1 = 7,8 kHz mit −41 dB. Kein Filter kann sie entfernen, weil sie im Hörbereich liegen. Mit 50 und 100 kHz sinkt der stärkste Störton auf −68 dB.

## Aufspielen

**Fertige Firmware:** BOOTSEL gedrückt halten, USB einstecken und die `.uf2`-Datei auf das Laufwerk ziehen.

**Arduino IDE:**

1. Boardverwalter-URL eintragen: `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. Boardpaket „Raspberry Pi Pico/RP2040/RP2350“ installieren, Board „Raspberry Pi Pico“ wählen
3. Tools → USB Stack → Adafruit TinyUSB
4. Bibliotheken installieren: „MIDI Library“ (FortySevenEffects), für die Tastatur zusätzlich „Adafruit MPR121“

## Inbetriebnahme

1. Testgerät einschalten: C-E-G muss zu hören sein.
2. Testgerät per USB am PC mit Noten versorgen.
3. Tastatur einschalten, ohne die Tasten zu berühren. Danach leuchtet die LED bei Berührung.
4. MIDI-Out der Tastatur per DIN-Kabel mit MIDI-In des Testgeräts verbinden.
