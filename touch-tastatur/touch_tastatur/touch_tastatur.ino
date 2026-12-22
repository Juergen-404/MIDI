/*
  Touch-Tastatur: 12 Touch-Tasten -> MIDI-Out ueber DIN und USB
  Board:  Raspberry Pi Pico (RP2040)
  Sensor: Adafruit 1982 (MPR121) an I2C

  Arduino IDE:
    Boardpaket  "Raspberry Pi Pico/RP2040/RP2350" von Earle F. Philhower
    Tools > USB Stack > "Adafruit TinyUSB"
    Bibliotheken "MIDI Library" (FortySevenEffects) und "Adafruit MPR121"

  Pins:
    GP4  SDA, GP5 SCL  -> MPR121
    GP0  UART0 TX      -> DIN-Buchse (MIDI-Out)
    LED  leuchtet, solange eine Taste beruehrt ist; blinkt, wenn der Sensor fehlt
*/
#ifndef USE_TINYUSB
#error "Bitte Tools > USB Stack > Adafruit TinyUSB auswaehlen"
#endif

#include <Adafruit_MPR121.h>
#include <Adafruit_TinyUSB.h>
#include <MIDI.h>
#include <Wire.h>

// ---------- Einstellungen ----------
const uint8_t MIDI_CHANNEL = 1;
const uint8_t VELOCITY = 100;  // Der Sensor misst keine Anschlagstaerke
// Note je Taste 0..11: C4 bis H4 (60 = mittleres C)
const uint8_t NOTES[12] = {60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71};
// Kleiner = empfindlicher. TOUCH muss groesser als RELEASE sein.
const uint8_t TOUCH_THRESHOLD = 12;
const uint8_t RELEASE_THRESHOLD = 6;

const uint8_t PIN_SDA = 4, PIN_SCL = 5;
const uint8_t SENSOR_ADDRESS = 0x5A;
const uint16_t READ_ERROR = 0x0FFF;  // Bei I2C-Fehler liefert die Bibliothek lauter Einsen

Adafruit_USBD_MIDI usbMidi;
MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, midiDin);
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usbMidi, midiUsb);

Adafruit_MPR121 sensor;
bool sensorOk = false;
uint32_t lastAttempt = 0;
uint16_t lastTouched = 0;

void sendKey(uint8_t key, bool pressed) {
  uint8_t note = NOTES[key];
  if (pressed) {
    midiDin.sendNoteOn(note, VELOCITY, MIDI_CHANNEL);
    midiUsb.sendNoteOn(note, VELOCITY, MIDI_CHANNEL);
  } else {
    midiDin.sendNoteOff(note, 0, MIDI_CHANNEL);
    midiUsb.sendNoteOff(note, 0, MIDI_CHANNEL);
  }
  if (Serial) Serial.printf("Taste %2d  Note %3d  %s\n", key, note, pressed ? "an" : "aus");
}

// Sendet nur die Tasten, die sich seit dem letzten Aufruf geaendert haben
void updateKeys(uint16_t touched) {
  uint16_t changed = touched ^ lastTouched;
  for (uint8_t key = 0; key < 12; key++)
    if (changed & (1 << key)) sendKey(key, touched & (1 << key));
  lastTouched = touched;
}

void connectSensor() {
  if (lastAttempt && millis() - lastAttempt < 500) return;
  lastAttempt = millis();
  sensorOk = sensor.begin(SENSOR_ADDRESS, &Wire, TOUCH_THRESHOLD, RELEASE_THRESHOLD, true);
  if (!sensorOk) {
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
    if (Serial) Serial.println("MPR121 nicht gefunden - Verdrahtung pruefen");
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);

  if (!TinyUSBDevice.isInitialized()) TinyUSBDevice.begin(0);
  Serial.begin(115200);
  TinyUSBDevice.setProductDescriptor("Touch-Tastatur");
  usbMidi.setStringDescriptor("Touch-Tastatur");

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

  Wire.setSDA(PIN_SDA);
  Wire.setSCL(PIN_SCL);
}

void loop() {
  midiUsb.read();  // Eingehendes USB-MIDI verwerfen, damit der Puffer nicht volllaeuft

  if (!sensorOk) {
    connectSensor();
    return;
  }

  uint16_t touched = sensor.touched();
  if (touched == READ_ERROR) {
    updateKeys(0);  // Keine haengenden Toene, wenn der Sensor ausfaellt
    sensorOk = false;
    return;
  }
  updateKeys(touched);
  digitalWrite(LED_BUILTIN, touched != 0);
  delay(1);
}
