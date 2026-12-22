// Kleiner polyphoner Synthesizer (nur Ganzzahl-Arithmetik pro Sample).
// Bewusst ohne Arduino-Abhaengigkeiten, damit er auch am PC testbar ist.
#pragma once
#include <math.h>
#include <stdint.h>

class Synth {
public:
  static constexpr int VOICES = 8;

  void begin(uint32_t sampleRate) {
    _rate = sampleRate;
    buildWaves();
    for (Voice &v : _v) v = Voice();
  }

  // Verarbeitet eine MIDI-Kanalnachricht. Alle Kanaele werden gespielt (Omni).
  void midi(uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t ch = status & 0x0F;
    switch (status & 0xF0) {
      case 0x90:
        if (d2) noteOn(ch, d1, d2);
        else noteOff(ch, d1);  // Note On mit Velocity 0 = Note Off
        break;
      case 0x80: noteOff(ch, d1); break;
      case 0xB0: controlChange(d1, d2); break;
      case 0xC0: _wave = d1 % WAVES; break;
      case 0xE0:  // Pitch Bend, +/- 2 Halbtoene
        _bend = powf(2.0f, (((d2 << 7) | d1) - 8192) / 8192.0f * 2.0f / 12.0f);
        for (Voice &v : _v) v.inc = increment(v.note);
        break;
    }
  }

  int16_t render() {
    int32_t mix = 0;
    for (Voice &v : _v) {
      if (v.gate) {
        v.env += (ENV_MAX - v.env) >> 6;  // Attack, ca. 1,3 ms Zeitkonstante
      } else if (v.env) {
        v.env -= (v.env >> 12) + 1;       // Release, ca. 80 ms Zeitkonstante
      } else {
        continue;
      }
      v.phase += v.inc;
      int32_t s = _waves[_wave][v.phase >> (32 - TABLE_BITS)];
      s = (s * (v.env >> 9)) >> 15;
      mix += s * v.velocity / 127;
    }
    mix = mix * _volume / 127;
    mix = mix * 11 / 32;  // Eine Stimme = ca. 1/3 Vollaussteuerung
    if (mix > 32767) mix = 32767;
    if (mix < -32768) mix = -32768;
    return mix;
  }

private:
  static constexpr int TABLE_BITS = 10;
  static constexpr int TABLE_SIZE = 1 << TABLE_BITS;
  static constexpr int WAVES = 4;  // Sinus, Dreieck, Rechteck, Orgel
  static constexpr int32_t ENV_MAX = (1 << 24) - 1;

  struct Voice {
    uint32_t phase = 0, inc = 0, age = 0;
    int32_t env = 0;
    uint8_t note = 0, ch = 0, velocity = 0;
    bool gate = false;       // Ton klingt (Taste oder Pedal)
    bool sustained = false;  // Taste losgelassen, vom Pedal gehalten
  };

  Voice _v[VOICES];
  int16_t _waves[WAVES][TABLE_SIZE];
  uint32_t _rate = 50000, _age = 0;
  float _bend = 1.0f;
  int32_t _volume = 127;
  uint8_t _wave = 3;
  bool _pedal = false;

  uint32_t increment(uint8_t note) const {
    float f = 440.0f * powf(2.0f, (note - 69) / 12.0f) * _bend;
    return (uint32_t)(f / _rate * 4294967296.0f);
  }

  void noteOn(uint8_t ch, uint8_t note, uint8_t velocity) {
    // Reihenfolge: gleiche Note neu anschlagen, sonst leiseste losgelassene
    // Stimme, sonst die aelteste klingende.
    Voice *best = nullptr;
    for (Voice &v : _v)
      if (v.gate && v.note == note && v.ch == ch) best = &v;
    if (!best)
      for (Voice &v : _v)
        if (!v.gate && (!best || v.env < best->env)) best = &v;
    if (!best)
      for (Voice &v : _v)
        if (!best || v.age < best->age) best = &v;
    if (best->env == 0) best->phase = 0;
    best->ch = ch;
    best->note = note;
    best->velocity = velocity;
    best->inc = increment(note);
    best->age = ++_age;
    best->gate = true;
    best->sustained = false;
  }

  void noteOff(uint8_t ch, uint8_t note) {
    for (Voice &v : _v)
      if (v.gate && v.note == note && v.ch == ch) {
        if (_pedal) v.sustained = true;
        else v.gate = false;
      }
  }

  void controlChange(uint8_t cc, uint8_t value) {
    switch (cc) {
      case 7: _volume = value; break;
      case 64:
        _pedal = value >= 64;
        if (!_pedal)
          for (Voice &v : _v)
            if (v.sustained) v.gate = v.sustained = false;
        break;
      case 120:  // All Sound Off
      case 123:  // All Notes Off
        for (Voice &v : _v) {
          v.gate = v.sustained = false;
          if (cc == 120) v.env = 0;
        }
        break;
    }
  }

  void buildWaves() {
    for (int i = 0; i < TABLE_SIZE; i++) {
      float x = 2.0f * (float)M_PI * i / TABLE_SIZE;
      float tri = 0, sq = 0;
      for (int n = 1; n <= 9; n += 2) {
        tri += ((n / 2) % 2 ? -1.0f : 1.0f) * sinf(n * x) / (n * n);
        sq += sinf(n * x) / n;
      }
      _waves[0][i] = 32000 * sinf(x);
      _waves[1][i] = 32000 * tri / 1.25f;
      _waves[2][i] = 32000 * sq / 1.05f;
      _waves[3][i] = 32000 * (sinf(x) + 0.5f * sinf(2 * x) + 0.25f * sinf(4 * x)) / 1.75f;
    }
  }
};
