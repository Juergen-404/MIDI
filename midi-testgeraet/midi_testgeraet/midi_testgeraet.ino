/*
  MIDI-Testgeraet: MIDI-In (DIN und USB) -> Analogton an 3,5-mm-Klinke
  Board: Raspberry Pi Pico (RP2040)

  Arduino IDE:
    Boardpaket  "Raspberry Pi Pico/RP2040/RP2350" von Earle F. Philhower
    Tools > USB Stack > "Adafruit TinyUSB"
    Bibliothek  "MIDI Library" von Francois Best (FortySevenEffects)

  Pins:
    GP1   MIDI-In (UART0 RX) vom Optokoppler H11L1
    GP15  Audio-PWM -> RC-Filter -> Klinke
    LED   blitzt bei jeder empfangenen MIDI-Nachricht

  Kern 0 empfaengt MIDI, Kern 1 rechnet ausschliesslich den Ton.
*/
#ifndef USE_TINYUSB
#error "Bitte Tools > USB Stack > Adafruit TinyUSB auswaehlen"
#endif

#include <Adafruit_TinyUSB.h>
#include <MIDI.h>
#include <PWMAudio.h>
#include <pico/util/queue.h>
#include "synth.h"

const uint8_t PIN_AUDIO = 15;
// PWM_RATE muss ein ganzzahliges Vielfaches von SAMPLE_RATE sein, sonst entstehen
// Mischprodukte im Hoerbereich. Beide Werte teilen den Systemtakt (200 MHz) exakt.
const uint32_t SAMPLE_RATE = 50000;
const uint32_t PWM_RATE = 2 * SAMPLE_RATE;

Adafruit_USBD_MIDI usbMidi;
MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, midiDin);
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usbMidi, midiUsb);

PWMAudio audio(PIN_AUDIO);
Synth synth;

struct MidiEvent {
  uint8_t status, d1, d2;
};
queue_t events;  // Kern 0 -> Kern 1
volatile bool queueReady = false;
uint32_t ledOffAt = 0;

void sendToSynth(uint8_t status, uint8_t d1, uint8_t d2) {
  MidiEvent e = {status, d1, d2};
  queue_add_blocking(&events, &e);
}

void logMessage(const char *source, uint8_t status, uint8_t d1, uint8_t d2) {
  if (!Serial) return;  // Kein serieller Monitor offen
  const char *name = "?";
  switch (status & 0xF0) {
    case 0x80: name = "Note Off"; break;
    case 0x90: name = d2 ? "Note On" : "Note Off (Vel 0)"; break;
    case 0xA0: name = "Poly Aftertouch"; break;
    case 0xB0: name = "Control Change"; break;
    case 0xC0: name = "Program Change"; break;
    case 0xD0: name = "Aftertouch"; break;
    case 0xE0: name = "Pitch Bend"; break;
  }
  Serial.printf("%s  Kanal %2d  %-16s  %3d %3d\n", source, (status & 0x0F) + 1, name, d1, d2);
}

template <class Port>
void poll(Port &port, const char *source) {
  while (port.read()) {
    uint8_t type = port.getType();
    if (type >= 0xF0) continue;  // SysEx, Clock, Active Sensing ignorieren
    uint8_t status = type | (port.getChannel() - 1);
    uint8_t d1 = port.getData1(), d2 = port.getData2();
    sendToSynth(status, d1, d2);
    logMessage(source, status, d1, d2);
    digitalWrite(LED_BUILTIN, HIGH);
    ledOffAt = millis() + 50;
  }
}

// ---------- Kern 0: MIDI ----------

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  queue_init(&events, sizeof(MidiEvent), 64);
  queueReady = true;

  if (!TinyUSBDevice.isInitialized()) TinyUSBDevice.begin(0);
  Serial.begin(115200);
  TinyUSBDevice.setProductDescriptor("MIDI-Testgeraet");
  usbMidi.setStringDescriptor("MIDI-Testgeraet");

  midiUsb.begin(MIDI_CHANNEL_OMNI);
  midiUsb.turnThruOff();
  midiDin.begin(MIDI_CHANNEL_OMNI);  // stellt Serial1 auf 31250 Baud
  midiDin.turnThruOff();

  // Neu anmelden, falls der PC das Geraet schon ohne MIDI erkannt hat
  if (TinyUSBDevice.mounted()) {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }

  // Selbsttest: C-E-G. Hoerbar = Audioteil funktioniert, auch ohne MIDI.
  const uint8_t jingle[] = {60, 64, 67};
  for (uint8_t note : jingle) {
    sendToSynth(0x90, note, 100);
    delay(180);
    sendToSynth(0x80, note, 0);
  }
}

void loop() {
  poll(midiDin, "DIN");
  poll(midiUsb, "USB");
  if (ledOffAt && (int32_t)(millis() - ledOffAt) >= 0) {
    digitalWrite(LED_BUILTIN, LOW);
    ledOffAt = 0;
  }
}

// ---------- Kern 1: Ton ----------

void setup1() {
  while (!queueReady) delay(1);
  synth.begin(SAMPLE_RATE);
  audio.setBuffers(4, 32);  // kleine Puffer: nur ca. 3 ms Verzoegerung
  audio.begin(SAMPLE_RATE, PWM_RATE);
}

void loop1() {
  MidiEvent e;
  while (queue_try_remove(&events, &e)) synth.midi(e.status, e.d1, e.d2);
  for (int i = 0; i < 16; i++) audio.write(synth.render());  // wartet bei vollem Puffer
}
