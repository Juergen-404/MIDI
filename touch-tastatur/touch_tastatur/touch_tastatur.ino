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
    GP0  serielle Meldungen (115200 Baud), nur im Betrieb mit USB-Keyboard

  LED:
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
// Mappingtabelle: Sensoreingang 0..11 -> MIDI-Note (60 = C4).
// Sie gleicht die vertauschten Loetverbindungen aus, sodass die Tasten von links
// nach rechts F4 bis E5 (65..76) spielen. Eine Oktave tiefer: ueberall 12 abziehen.
const uint8_t NOTES[12] = {
  65,  // Eingang  0 = Taste  1 von links -> F
  68,  // Eingang  1 = Taste  4 von links -> Gis
  67,  // Eingang  2 = Taste  3 von links -> G
  73,  // Eingang  3 = Taste  9 von links -> Cis
  74,  // Eingang  4 = Taste 10 von links -> D
  70,  // Eingang  5 = Taste  6 von links -> B
  69,  // Eingang  6 = Taste  5 von links -> A
  71,  // Eingang  7 = Taste  7 von links -> H
  72,  // Eingang  8 = Taste  8 von links -> C
  66,  // Eingang  9 = Taste  2 von links -> Fis
  76,  // Eingang 10 = Taste 12 von links -> E
  75,  // Eingang 11 = Taste 11 von links -> Dis
};
// Kleiner = empfindlicher. TOUCH muss groesser als RELEASE sein.
const uint8_t TOUCH_THRESHOLD = 12;
const uint8_t RELEASE_THRESHOLD = 6;

const uint8_t PIN_SDA = 4, PIN_SCL = 5;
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

void sendKey(uint8_t key, bool pressed) {
  sendNote(MIDI_CHANNEL, NOTES[key], pressed ? VELOCITY : 0);
  if (LOG) LOG.printf("Eingang %2d  Note %3d  %s\n", key, NOTES[key], pressed ? "an" : "aus");
}

// Sendet nur die Tasten, die sich seit dem letzten Aufruf geaendert haben
void updateKeys(uint16_t touched) {
  uint16_t changed = touched ^ lastTouched;
  for (uint8_t key = 0; key < 12; key++)
    if (changed & (1 << key)) sendKey(key, touched & (1 << key));
  lastTouched = touched;
}

void pollSensor() {
  if (!sensorOk) {
    if (lastSensorAttempt && millis() - lastSensorAttempt < 500) return;
    lastSensorAttempt = millis();
    sensorOk = sensor.begin(SENSOR_ADDRESS, &Wire, TOUCH_THRESHOLD, RELEASE_THRESHOLD, true);
    if (!sensorOk && LOG) LOG.println("MPR121 nicht gefunden - Verdrahtung pruefen");
    return;
  }
  uint16_t touched = sensor.touched();
  if (touched == READ_ERROR) {
    touched = 0;  // Keine haengenden Toene, wenn der Sensor ausfaellt
    sensorOk = false;
  }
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
  pollSensor();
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
