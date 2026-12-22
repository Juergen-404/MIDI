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
