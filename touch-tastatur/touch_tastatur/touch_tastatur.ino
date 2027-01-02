/*
  Touch-Tastatur: 12 Touch-Tasten -> MIDI ueber WLAN (RTP-MIDI / AppleMIDI)
  Board:  Raspberry Pi Pico W (RP2040)
  Sensor: Adafruit 1982 (MPR121) an I2C

  Der "USB Stack" im Menue Werkzeuge legt fest, wozu die USB-Buchse dient:
    "Pico SDK"                        Strom von der Powerbank oder vom PC
    "Adafruit TinyUSB Host (native)"  Eingang fuer ein USB-MIDI-Keyboard, das auf
                                      Kanal 2 weitergegeben wird. Die Powerbank
                                      gehoert dann an VBUS (Pin 40) und GND.

  Der Pico W baut ein eigenes WLAN auf (Access Point), in das sich der Laptop
  einwaehlt. Alternativ verbindet er sich mit einem vorhandenen WLAN.

  Vor dem Kompilieren: wlan_zugang.beispiel.h als wlan_zugang.h kopieren und
  dort Betriebsart, Namen und Passwoerter eintragen.

  Arduino IDE:
    Boardpaket   "Raspberry Pi Pico/RP2040/RP2350" von Earle F. Philhower
    Board        "Raspberry Pi Pico W"
    Bibliotheken "AppleMIDI" (lathoub), "MIDI Library" (FortySevenEffects),
                 "Adafruit MPR121"

  Pins:
    GP4  SDA, GP5 SCL  -> MPR121
    GP14 Kippschalter nach GND ("Kill-Switch"): geschlossen = Touch-Tasten stumm
    GP16 bis GP20      -> Oktavanzeige, 5 LEDs mit je 1 kOhm nach GND
    GP0  serielle Meldungen (115200 Baud), nur im Betrieb mit USB-Keyboard

  Oktave waehlen: Taste 0 und Taste 11 (ganz links und ganz rechts) zusammen halten,
  bis die Oktavanzeige blinkt. Dann antippen:
    Taste 1 = +1, Taste 2 = +2, Taste 10 = -1, Taste 9 = -2, Taste 0 oder 11 = normal

  LED auf dem Pico:
    blinkt schnell   Sensor nicht gefunden
    blinkt langsam   wartet auf WLAN oder PC
    leuchtet         mit dem PC verbunden; geht aus, solange eine Taste beruehrt ist
*/
#if !__has_include("wlan_zugang.h")
#error "Bitte wlan_zugang.beispiel.h als wlan_zugang.h kopieren und WLAN-Daten eintragen"
#endif

#include "wlan_zugang.h"

#if !defined(WLAN_ACCESS_POINT) || !defined(AP_NAME) || !defined(AP_PASSWORT)
#error "wlan_zugang.h ist veraltet: bitte WLAN_ACCESS_POINT, AP_NAME und AP_PASSWORT aus wlan_zugang.beispiel.h ergaenzen"
#endif
static_assert(sizeof(AP_PASSWORT) > 8, "AP_PASSWORT braucht mindestens 8 Zeichen");

#include <WiFi.h>
#include <WiFiUdp.h>
#include <LEAmDNS.h>
#include <Wire.h>
#include <Adafruit_MPR121.h>
#include <AppleMIDI.h>

#ifdef USE_TINYUSB_HOST
#include <Adafruit_TinyUSB.h>
#define LOG Serial1  // Die USB-Buchse gehoert dem Keyboard
#else
#define LOG Serial
#endif

// ---------- Einstellungen ----------
#define DEVICE_NAME "Touch-Tastatur"         // Name der Sitzung am PC
const char HOSTNAME[] = "touch-tastatur";    // erreichbar als touch-tastatur.local
const uint8_t MIDI_CHANNEL = 1;
const uint8_t KEYBOARD_CHANNEL = 2;  // USB-Keyboard, unabhaengig von dessen eigener Einstellung
const uint8_t VELOCITY = 100;  // Der Sensor misst keine Anschlagstaerke
// Mappingtabelle: Sensoreingang 0..11 -> Taste 0..11, von links nach rechts gezaehlt.
// Sie gleicht die vertauschten Loetverbindungen aus.
const uint8_t KEYS[12] = {
  0,   // Eingang  0 -> F
  3,   // Eingang  1 -> Gis
  2,   // Eingang  2 -> G
  8,   // Eingang  3 -> Cis
  9,   // Eingang  4 -> D
  5,   // Eingang  5 -> B
  4,   // Eingang  6 -> A
  6,   // Eingang  7 -> H
  7,   // Eingang  8 -> C
  1,   // Eingang  9 -> Fis
  11,  // Eingang 10 -> E
  10,  // Eingang 11 -> Dis
};
const uint8_t LOWEST_NOTE = 65;  // Taste 0 spielt F4, jede weitere einen Halbton hoeher (60 = C4)
// Kleiner = empfindlicher. TOUCH muss groesser als RELEASE sein.
const uint8_t TOUCH_THRESHOLD = 12;
const uint8_t RELEASE_THRESHOLD = 6;

const uint32_t CHORD_MS = 500;            // so lange Taste 0 und 11 fuer die Oktavwahl halten
const uint32_t SELECT_TIMEOUT_MS = 5000;  // danach endet die Oktavwahl ohne Aenderung
const uint8_t DISPLAY_BRIGHTNESS = 60;    // Oktavanzeige, 1 (dunkel) bis 255 (hell)

const uint8_t PIN_SDA = 4, PIN_SCL = 5;
const uint8_t PIN_MUTE = 14;
const uint8_t PIN_DISPLAY[5] = {16, 17, 18, 19, 20};  // Oktave -2, -1, 0, +1, +2
const uint8_t SENSOR_ADDRESS = 0x5A;
const uint16_t READ_ERROR = 0x0FFF;  // Bei I2C-Fehler liefert die Bibliothek lauter Einsen
const IPAddress AP_ADDRESS(192, 168, 4, 1);  // feste Adresse im eigenen WLAN
const uint32_t WIFI_RETRY_MS = 15000;
const uint32_t REPEAT_OFF_MS = 100;
const uint32_t STATION_CHECK_MS = 500;

// Erzeugt "MIDI" (Noten senden) und "AppleMIDI" (Sitzung), UDP-Ports 5004 und 5005
APPLEMIDI_CREATE_INSTANCE(WiFiUDP, MIDI, DEVICE_NAME, DEFAULT_CONTROL_PORT);

Adafruit_MPR121 sensor;
bool sensorOk = false;
uint32_t lastSensorAttempt = 0;
uint16_t lastTouched = 0;

bool servicesStarted = false;
bool wifiWasConnected = false;
uint32_t lastWifiAttempt = 0;
int connectedPcs = 0;

// ---------- Noten senden ----------

// WLAN-Pakete koennen verloren gehen. Ein verlorenes Note Off waere ein
// haengender Ton, deshalb wird jedes Note Off kurz darauf wiederholt.
bool repeatOff[17][128];  // [Kanal][Note]
bool repeatPending = false;
uint32_t lastRelease = 0;

void sendNote(uint8_t channel, uint8_t note, uint8_t velocity) {  // velocity 0 = Note Off
  if (velocity) MIDI.sendNoteOn(note, velocity, channel);
  else MIDI.sendNoteOff(note, 0, channel);
  repeatOff[channel][note] = velocity == 0;
  if (velocity == 0) {
    repeatPending = true;
    lastRelease = millis();
  }
}

void repeatNoteOffs() {
  if (!repeatPending || millis() - lastRelease < REPEAT_OFF_MS) return;
  for (uint8_t channel : {MIDI_CHANNEL, KEYBOARD_CHANNEL})
    for (uint8_t note = 0; note < 128; note++)
      if (repeatOff[channel][note]) {
        MIDI.sendNoteOff(note, 0, channel);
        repeatOff[channel][note] = false;
      }
  repeatPending = false;
}

// ---------- Touch-Tasten ----------

// Alle Tastenmasken sind nach Tastenposition geordnet: Bit 0 = ganz links.
const uint16_t CHORD = 1 << 0 | 1 << 11;

int8_t octave = 0;
bool muted = false;
bool selecting = false;       // Oktavwahl aktiv, Anzeige blinkt
bool waitForRelease = false;  // nach der Oktavwahl erst wieder spielen, wenn alles losgelassen ist
uint32_t selectStart = 0;
uint32_t chordStart = 0;      // 0 = Taste 0 und 11 werden nicht gehalten
uint8_t sounding[12];         // klingende Note je Taste, 0 = keine

void stopKey(uint8_t key) {
  if (!sounding[key]) return;
  sendNote(MIDI_CHANNEL, sounding[key], 0);  // dieselbe Note wie beim Anschlag, auch nach Oktavwechsel
  if (LOG) LOG.printf("Taste %2d  Note %3d  aus\n", key, sounding[key]);
  sounding[key] = 0;
}

void startKey(uint8_t key) {
  sounding[key] = LOWEST_NOTE + key + 12 * octave;
  sendNote(MIDI_CHANNEL, sounding[key], VELOCITY);
  if (LOG) LOG.printf("Taste %2d  Note %3d  an\n", key, sounding[key]);
}

void stopAllKeys() {
  for (uint8_t key = 0; key < 12; key++) stopKey(key);
}

// Wertet die erste neu beruehrte Taste der Oktavwahl aus
void selectOctave(uint16_t pressed) {
  int8_t choice;
  if (pressed & 1 << 1) choice = 1;
  else if (pressed & 1 << 2) choice = 2;
  else if (pressed & 1 << 10) choice = -1;
  else if (pressed & 1 << 9) choice = -2;
  else if (pressed & CHORD) choice = 0;
  else return;  // Die uebrigen Tasten haben hier keine Funktion
  octave = choice;
  selecting = false;
  waitForRelease = true;
  if (LOG) LOG.printf("Oktave %+d\n", octave);
}

void updateKeys(uint16_t touched) {
  uint16_t pressed = touched & ~lastTouched;
  uint16_t released = lastTouched & ~touched;
  lastTouched = touched;

  for (uint8_t key = 0; key < 12; key++)
    if (released & 1 << key) stopKey(key);

  if (selecting) {
    selectOctave(pressed);
    if (selecting && millis() - selectStart > SELECT_TIMEOUT_MS) {
      selecting = false;
      waitForRelease = true;
    }
    return;
  }

  if (waitForRelease) {
    if (touched) return;
    waitForRelease = false;
  }

  if (!muted)
    for (uint8_t key = 0; key < 12; key++)
      if (pressed & 1 << key) startKey(key);

  // Nur Taste 0 und 11, keine weitere: nach CHORD_MS beginnt die Oktavwahl
  if (touched != CHORD) chordStart = 0;
  else if (!chordStart) chordStart = millis();
  else if (millis() - chordStart >= CHORD_MS) {
    chordStart = 0;
    selecting = true;
    selectStart = millis();
    stopAllKeys();
    if (LOG) LOG.println("Oktavwahl");
  }
}

// Kippschalter entprellt einlesen. Das USB-Keyboard auf Kanal 2 bleibt unberuehrt.
void pollMuteSwitch() {
  static uint32_t lastSame = 0;
  bool closed = digitalRead(PIN_MUTE) == LOW;
  if (closed == muted) lastSame = millis();
  else if (millis() - lastSame >= 20) {
    muted = closed;
    if (muted) stopAllKeys();
    if (LOG) LOG.println(muted ? "Touch-Tasten stumm" : "Touch-Tasten aktiv");
  }
}

// Eine von fuenf LEDs zeigt die Oktave. Waehrend der Oktavwahl blinken alle.
void updateDisplay() {
  uint8_t leds = selecting ? (millis() / 200 % 2 ? 0b11111 : 0) : 1 << (octave + 2);
  static uint8_t last = 0;
  if (leds == last) return;
  for (uint8_t i = 0; i < 5; i++) analogWrite(PIN_DISPLAY[i], leds & 1 << i ? DISPLAY_BRIGHTNESS : 0);
  last = leds;
}

void pollSensor() {
  if (!sensorOk) {
    if (lastSensorAttempt && millis() - lastSensorAttempt < 500) return;
    lastSensorAttempt = millis();
    sensorOk = sensor.begin(SENSOR_ADDRESS, &Wire, TOUCH_THRESHOLD, RELEASE_THRESHOLD, true);
    if (!sensorOk && LOG) LOG.println("MPR121 nicht gefunden - Verdrahtung pruefen");
    return;
  }
  uint16_t inputs = sensor.touched();
  if (inputs == READ_ERROR) {
    inputs = 0;  // Keine haengenden Toene, wenn der Sensor ausfaellt
    sensorOk = false;
  }
  uint16_t touched = 0;
  for (uint8_t i = 0; i < 12; i++)
    if (inputs & 1 << i) touched |= 1 << KEYS[i];
  updateKeys(touched);
}

// ---------- USB-Keyboard ----------

#ifdef USE_TINYUSB_HOST
Adafruit_USBH_Host USBHost;

void tuh_midi_mount_cb(uint8_t, const tuh_midi_mount_cb_t *) {
  LOG.println("USB-Keyboard angeschlossen");
}

void tuh_midi_umount_cb(uint8_t) {
  LOG.println("USB-Keyboard getrennt");
  MIDI.sendControlChange(64, 0, KEYBOARD_CHANNEL);   // Haltepedal loesen
  MIDI.sendControlChange(123, 0, KEYBOARD_CHANNEL);  // alle Noten aus
}

void pollKeyboard() {
  USBHost.task();
  uint8_t p[4];  // USB-MIDI-Paket: Kennung, Status, Daten 1, Daten 2
  for (uint8_t i = 0; i < CFG_TUH_MIDI; i++)
    while (tuh_midi_mounted(i) && tuh_midi_packet_read(i, p)) {
      uint8_t type = p[1] & 0xF0, d1 = p[2] & 0x7F, d2 = p[3] & 0x7F;
      if (type == 0x90) sendNote(KEYBOARD_CHANNEL, d1, d2);
      else if (type == 0x80) sendNote(KEYBOARD_CHANNEL, d1, 0);
      else if (type >= 0xA0 && type < 0xF0)  // Regler, Pitch Bend, Aftertouch, Program Change
        MIDI.send((MIDI_NAMESPACE::MidiType)type, d1, d2, KEYBOARD_CHANNEL);
      else continue;  // SysEx, Clock usw. nicht weitergeben
      if (LOG) LOG.printf("Keyboard  %02X %3d %3d\n", type, d1, d2);
    }
}
#endif

// ---------- WLAN ----------

void startServices() {
  MDNS.begin(HOSTNAME);
  MDNS.addService("apple-midi", "udp", DEFAULT_CONTROL_PORT);  // macht die Tastatur am PC sichtbar

  AppleMIDI.setHandleConnected([](const APPLEMIDI_NAMESPACE::ssrc_t &, const char *name) {
    connectedPcs++;
    if (LOG) LOG.printf("Verbunden mit %s\n", name ? name : "PC");
  });
  AppleMIDI.setHandleDisconnected([](const APPLEMIDI_NAMESPACE::ssrc_t &) {
    if (connectedPcs > 0) connectedPcs--;
    if (LOG) LOG.println("Verbindung zum PC beendet");
  });
  MIDI.begin(MIDI_CHANNEL_OMNI);
  servicesStarted = true;
}

bool wifiReady() {
#if WLAN_ACCESS_POINT
  return WiFi.softAPIP().isSet();
#else
  return WiFi.status() == WL_CONNECTED;
#endif
}

// Verschwindet der PC, ohne sich abzumelden, wuerde die AppleMIDI-Bibliothek seine
// naechste Einladung bis zu 61 Sekunden lang ignorieren. Deshalb wird die Sitzung
// beendet, sobald kein Geraet mehr im WLAN ist oder das WLAN selbst ausfaellt.
void endSessions() {
  if (connectedPcs == 0) return;
  if (LOG) LOG.println("WLAN-Verbindung verloren, Sitzung beendet");
  AppleMIDI.sendEndSession();
  connectedPcs = 0;
}

void pollWifi() {
  bool connected = wifiReady();
#if WLAN_ACCESS_POINT
  static uint32_t lastCheck = 0;
  static int stations = 0;
  if (connected && millis() - lastCheck > STATION_CHECK_MS) {
    lastCheck = millis();
    int now = WiFi.softAPgetStationNum();
    if (now != stations && LOG) LOG.printf("Geraete im WLAN: %d\n", now);
    stations = now;
    if (stations == 0) endSessions();
  }
#endif
  if (!connected && wifiWasConnected) endSessions();
  if (connected && !wifiWasConnected) {
#if WLAN_ACCESS_POINT
    if (LOG) LOG.printf("WLAN \"%s\" bereit, IP-Adresse %s\n", AP_NAME, WiFi.softAPIP().toString().c_str());
#else
    if (LOG) LOG.printf("WLAN verbunden, IP-Adresse %s\n", WiFi.localIP().toString().c_str());
#endif
    if (!servicesStarted) startServices();
  }
  if (!connected && (!lastWifiAttempt || millis() - lastWifiAttempt > WIFI_RETRY_MS)) {
    lastWifiAttempt = millis();
#if WLAN_ACCESS_POINT
    if (LOG) LOG.printf("Starte eigenes WLAN \"%s\"\n", AP_NAME);
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(AP_ADDRESS, AP_ADDRESS, IPAddress(255, 255, 255, 0));
    WiFi.softAP(AP_NAME, AP_PASSWORT);  // Laptops erhalten ihre Adresse per DHCP
#else
    if (LOG) LOG.printf("Verbinde mit WLAN \"%s\"\n", WLAN_NAME);
    WiFi.beginNoBlock(WLAN_NAME, WLAN_PASSWORT);
#endif
    WiFi.noLowPowerMode();  // Energiesparen wuerde die Noten verzoegern
  }
  wifiWasConnected = connected;
}

// ---------- LED ----------

void updateLed() {
  bool on;
  if (!sensorOk) on = millis() / 100 % 2;
  else if (!wifiWasConnected || connectedPcs == 0) on = millis() / 500 % 2;
  else on = lastTouched == 0;

  static bool last = false;  // Die LED haengt am WLAN-Chip, daher nur bei Aenderung schreiben
  if (on != last) digitalWrite(LED_BUILTIN, on);
  last = on;
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(PIN_MUTE, INPUT_PULLUP);
  for (uint8_t pin : PIN_DISPLAY) pinMode(pin, OUTPUT);
  LOG.begin(115200);
#ifdef USE_TINYUSB_HOST
  USBHost.begin(0);
#endif
  Wire.setSDA(PIN_SDA);
  Wire.setSCL(PIN_SCL);
#if !WLAN_ACCESS_POINT
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
#endif
}

void loop() {
  pollWifi();
  pollMuteSwitch();
  pollSensor();
  updateDisplay();
#ifdef USE_TINYUSB_HOST
  pollKeyboard();
#endif
  if (servicesStarted) {
    repeatNoteOffs();
    MIDI.read();  // Haelt die Sitzung am Leben und verschickt die gesammelten Noten
    MDNS.update();
  }
  updateLed();
  delay(1);
}
