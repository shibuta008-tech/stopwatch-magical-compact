// Keys, scales and diatonic chords (Arduino-free: host tests).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace music {

enum Scale : uint8_t { MAJOR = 0, MINOR, HARMONIC, MELODIC, SCALES };
static constexpr int DEGREES = 7;
static constexpr int8_t STEPS[SCALES][DEGREES] = {
  { 0, 2, 4, 5, 7, 9, 11 },  // major
  { 0, 2, 3, 5, 7, 8, 10 },  // natural minor
  { 0, 2, 3, 5, 7, 8, 11 },  // harmonic minor
  { 0, 2, 3, 5, 7, 9, 11 },  // melodic minor (ascending)
};

static constexpr int MAX_NOTES = 5;     // bass + 4
static constexpr int WINDOW_LOW = 52;   // E3: the lowest upper note with no inversion is within an octave above
static constexpr int BASS_LOW = 36;     // C2 .. B2
static constexpr int VOICING_MAX = 7;   // inversions up / down

struct Chord {
  int n = 0;
  int8_t note[MAX_NOTES] = {};  // MIDI, ascending; note[0] is the bass if there is one
};

// Semitones above the tonic of scale degree d (0 ..), going on into the next octaves
inline int degreeStep(Scale s, int d) { return STEPS[s][d % DEGREES] + 12 * (d / DEGREES); }

// The diatonic chord on degree 0-6, close position from WINDOW_LOW, then `voicing` inversions up (+) or down (-)
inline Chord chord(int key, Scale scale, int degree, bool seventh, bool bass, int voicing) {
  Chord c;
  const int cnt = seventh ? 4 : 3;
  const int root = key + degreeStep(scale, degree);
  int v[4];
  for (int i = 0; i < cnt; ++i) {
    int m = key + degreeStep(scale, degree + 2 * i);
    v[i] = WINDOW_LOW + (((m - WINDOW_LOW) % 12) + 12) % 12;
  }
  for (int i = 1; i < cnt; ++i)
    for (int j = i; j > 0 && v[j] < v[j - 1]; --j) { const int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
  voicing = voicing > VOICING_MAX ? VOICING_MAX : voicing < -VOICING_MAX ? -VOICING_MAX : voicing;
  for (; voicing > 0; --voicing) {
    const int t = v[0] + 12;
    for (int i = 1; i < cnt; ++i) v[i - 1] = v[i];
    v[cnt - 1] = t;
  }
  for (; voicing < 0; ++voicing) {
    const int t = v[cnt - 1] - 12;
    for (int i = cnt - 1; i > 0; --i) v[i] = v[i - 1];
    v[0] = t;
  }
  if (bass) c.note[c.n++] = (int8_t)(BASS_LOW + ((root - BASS_LOW) % 12 + 12) % 12);
  for (int i = 0; i < cnt; ++i) c.note[c.n++] = (int8_t)v[i];
  return c;
}

// ---- names
// The tonic as written for each key: the spelling with fewer accidentals
inline const char* tonicName(int key, Scale s) {
  static const char* const MAJ[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
  static const char* const MIN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
  return s == MAJOR ? MAJ[key % 12] : MIN[key % 12];
}

// The degree's root, spelled on its own letter (A minor harmonic: G#, not Ab)
inline void rootName(int key, Scale s, int degree, char* out, size_t len) {
  static const char LET[] = "CDEFGAB";
  static const int8_t PC[] = { 0, 2, 4, 5, 7, 9, 11 };
  const char* t = tonicName(key, s);
  const int l0 = (int)(strchr(LET, t[0]) - LET);
  const int l = (l0 + degree) % 7;
  int acc = (key + STEPS[s][degree % DEGREES] - PC[l]) % 12;
  if (acc > 6) acc -= 12;
  if (acc < -6) acc += 12;
  char a[4] = "";
  for (int i = 0; i < 3 && i < (acc < 0 ? -acc : acc); ++i) { a[i] = acc < 0 ? 'b' : '#'; a[i + 1] = 0; }
  snprintf(out, len, "%c%s", LET[l], a);
}

enum Quality : uint8_t { Q_MAJ, Q_MIN, Q_DIM, Q_AUG };
inline Quality quality(Scale s, int d) {
  const int r = degreeStep(s, d), t = degreeStep(s, d + 2) - r, f = degreeStep(s, d + 4) - r;
  return t == 4 ? (f == 8 ? Q_AUG : Q_MAJ) : (f == 6 ? Q_DIM : Q_MIN);
}

// "Am", "Bdim", "G7", "Bm7b5", "CmM7" ...
inline void chordName(int key, Scale s, int d, bool seventh, char* out, size_t len) {
  char r[8];
  rootName(key, s, d, r, sizeof(r));
  const Quality q = quality(s, d);
  const char* suf;
  if (!seventh) {
    suf = q == Q_MAJ ? "" : q == Q_MIN ? "m" : q == Q_DIM ? "dim" : "aug";
  } else {
    const int sv = degreeStep(s, d + 6) - degreeStep(s, d);  // 9 dim, 10 minor, 11 major
    suf = q == Q_MAJ ? (sv == 11 ? "M7" : "7")
          : q == Q_MIN ? (sv == 11 ? "mM7" : "m7")
          : q == Q_DIM ? (sv == 9 ? "dim7" : "m7b5")
                       : (sv == 11 ? "augM7" : "aug7");
  }
  snprintf(out, len, "%s%s", r, suf);
}

// Roman numeral: upper case major / augmented, lower case minor / diminished
inline const char* roman(Scale s, int d) {
  static const char* const U[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
  static const char* const L[] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
  const Quality q = quality(s, d);
  return (q == Q_MAJ || q == Q_AUG ? U : L)[d % DEGREES];
}

}  // namespace music
