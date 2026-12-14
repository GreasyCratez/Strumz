// strumz_tables.h - Strumz's musical tables: chord shapes, the rhythm box's patterns and bass lines, chord memory
// progressions. Plain data, shared by the engine and the tests.
//
// SPDX-License-Identifier: MIT
//
// The patterns and bass lines are ours, written for this instrument in the plain styles such boxes offered (rock,
// slow rock, shuffle, swing, waltz, bossa, latin, disco, march, ballad) plus a boom bap beat for the MPC. Nothing is
// copied from any product's pattern ROM.

#pragma once

#include <cstdint>

namespace smz {

// ---- chords -----------------------------------------------------------------------------------------------------
// A chord type is a 12-bit mask of the semitones above its root (bit 0 = the root).
constexpr uint16_t M(int a, int b = -1, int c = -1, int d = -1, int e = -1)
{
    return (uint16_t)(1u | (a >= 0 ? 1u << (a % 12) : 0u) | (b >= 0 ? 1u << (b % 12) : 0u) | (c >= 0 ? 1u << (c % 12) : 0u)
                      | (d >= 0 ? 1u << (d % 12) : 0u) | (e >= 0 ? 1u << (e % 12) : 0u));
}

enum ChordType { kMaj, kMin, kDom7, kMaj7, kMin7, kDim, kAug, kSus4, kSus2, kSix, kMin6, kNine, kAdd9, kMin7b5,
                 kNumTypes };

constexpr uint16_t kTypeMask[kNumTypes] = {
    M(4, 7),          // Maj
    M(3, 7),          // min
    M(4, 7, 10),      // 7
    M(4, 7, 11),      // Maj7
    M(3, 7, 10),      // m7
    M(3, 6),          // dim
    M(4, 8),          // aug
    M(5, 7),          // sus4
    M(2, 7),          // sus2
    M(4, 7, 9),       // 6
    M(3, 7, 9),       // m6
    M(4, 7, 10, 14),  // 9
    M(4, 7, 14),      // add9
    M(3, 6, 10),      // m7b5
};

// The screen's chord keys and the Rows key mode, three rows like the classic chord-harp: major, minor, seventh.
// Two or three rows of one root held together (our reading of the button-combination idea):
//   major + seventh = Maj7, minor + seventh = m7, major + minor = dim, all three = aug.
inline int rowsType(bool maj, bool mnr, bool sev)
{
    if (maj && mnr && sev) return kAug;
    if (maj && mnr) return kDim;
    if (maj && sev) return kMaj7;
    if (mnr && sev) return kMin7;
    if (sev) return kDom7;
    if (mnr) return kMin;
    return kMaj;
}

// ---- the rhythm box ----------------------------------------------------------------------------------------------
// One bar per pattern. spb = steps per beat (4 = sixteenths, 3 = triplet eighths), beats = beats per bar.
// Drum strings, one character per step: '.' rest, 'o' ghost, 'x' hit, 'X' accent.
// Bass strings: '.' rest, 'R' root, '5' fifth, '3' third, '6' sixth, 'O' the root an octave up, 'b' flat seventh.
enum Drum { kKick, kSnare, kRim, kHat, kOpenHat, kClave, kBell, kNumDrums };

struct Pattern
{
    int spb, beats;
    float swing;                    // built-in swing (0..0.5 of a step), added to the Swing knob
    const char* drum[kNumDrums];    // nullptr = this voice does not play
    const char* bass;               // the Vamp bass line
};

constexpr int kNumPatterns = 12;

inline const Pattern& pattern(int i)
{
    static const Pattern p[kNumPatterns] = {
        // Rock
        { 4, 4, 0.0f, { "X.......X.x.....", "....X.......X...", nullptr, "x.x.x.x.x.x.x.x.", nullptr, nullptr, nullptr },
          "R.....R.5.....5." },
        // Rock 2: busier kick, sixteenth hats with accents, ghost snares
        { 4, 4, 0.0f, { "X..x..x.X.x.....", "....X..o....X..o", nullptr, "xoxoXoxoxoxoXoxo", nullptr, nullptr, nullptr },
          "R..R..R.5..5..5." },
        // Slow Rock: 12/8 feel
        { 3, 4, 0.0f, { "X.....X..x..", "...X.....X..", nullptr, "Xxxxxxxxxxxx", nullptr, nullptr, nullptr },
          "R.....5..3.." },
        // Shuffle
        { 3, 4, 0.0f, { "X.....X....o", "...X.....X..", nullptr, "x.xx.xx.xx.x", nullptr, nullptr, nullptr },
          "R..3..5..6.." },
        // Swing: soft four on the floor, ride on the beats with the skip note, rim on 2 and 4
        { 3, 4, 0.0f, { "o..o..o..o..", nullptr, "...x.....x..", "x..x.xx..x.x", nullptr, nullptr, nullptr },
          "R..3..5..O.." },
        // Waltz: 3/4, the bass on one and the chord on two and three
        { 4, 3, 0.0f, { "X...........", nullptr, "....x...x...", "x.o.x.o.x.o.", nullptr, nullptr, nullptr },
          "R.......5..." },
        // Bossa
        { 4, 4, 0.0f, { "X..xX..xX..xX..x", nullptr, "x..x..x...x.x...", "oooooooooooooooo", nullptr, nullptr, nullptr },
          "R.....5.R.....5." },
        // Latin
        { 4, 4, 0.0f, { "X.......X.......", nullptr, "....x.......x...", nullptr, nullptr, "x..x..x...x.x...", "x.x.X.x.x.x.X.x." },
          "R..5..R.5..R..5." },
        // Disco
        { 4, 4, 0.0f, { "X...X...X...X...", "....X.......X...", nullptr, "x...x...x...x...", "..x...x...x...x.", nullptr, nullptr },
          "R.O.R.O.R.O.R.O." },
        // Boom Bap: lazy sixteenths
        { 4, 4, 0.14f, { "X......xX.x.....", "....X.......X...", nullptr, "x.x.x.x.x.x.x.xo", nullptr, nullptr, nullptr },
          "R......R..5....." },
        // March
        { 4, 4, 0.0f, { "X...X...X...X...", "x.oxX.x.x.oxX.xo", nullptr, nullptr, nullptr, nullptr, nullptr },
          "R...5...R...5..." },
        // Ballad
        { 4, 4, 0.0f, { "X.........x.....", nullptr, "....x.......x...", "x.o.x.o.x.o.x.o.", nullptr, nullptr, nullptr },
          "R.......5......." },
    };
    return p[i < 0 ? 0 : (i >= kNumPatterns ? kNumPatterns - 1 : i)];
}

// ---- chord memory: progressions -----------------------------------------------------------------------------------
// Each step: semitones above the chord you hold, and the chord type of that bar.
struct ProgStep { int offset, type; };
struct Progression { int len; ProgStep step[12]; };

constexpr int kNumProgs = 9;   // index 0 = Off

inline const Progression& progression(int i)
{
    static const Progression p[kNumProgs] = {
        { 1, { { 0, -1 } } },                                                                     // Off: your chord
        { 4, { { 0, kMaj }, { 7, kMaj }, { 9, kMin }, { 5, kMaj } } },                             // I-V-vi-IV
        { 4, { { 0, kMaj }, { 9, kMin }, { 5, kMaj }, { 7, kMaj } } },                             // I-vi-IV-V
        { 4, { { 0, kMaj }, { 5, kMaj }, { 7, kMaj }, { 5, kMaj } } },                             // I-IV-V-IV
        { 4, { { 2, kMin7 }, { 7, kDom7 }, { 0, kMaj7 }, { 9, kDom7 } } },                         // ii-V-I-VI
        { 12, { { 0, kDom7 }, { 0, kDom7 }, { 0, kDom7 }, { 0, kDom7 }, { 5, kDom7 }, { 5, kDom7 }, // 12-bar blues
                { 0, kDom7 }, { 0, kDom7 }, { 7, kDom7 }, { 5, kDom7 }, { 0, kDom7 }, { 7, kDom7 } } },
        { 4, { { 0, kMin }, { 8, kMaj }, { 3, kMaj }, { 10, kMaj } } },                            // i-VI-III-VII
        { 4, { { 0, kMin }, { 5, kMin }, { 7, kMin }, { 0, kMin } } },                             // i-iv-v-i
        { 4, { { 0, kMaj }, { 10, kMaj }, { 5, kMaj }, { 0, kMaj } } },                            // I-bVII-IV-I
    };
    return p[i < 0 ? 0 : (i >= kNumProgs ? kNumProgs - 1 : i)];
}

}  // namespace smz
