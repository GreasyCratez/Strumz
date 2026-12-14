// strumz_programs.h - Strumz factory programs, and how a full set of parameter values becomes engine settings.
// Shared by the plugin (src/Strumz.cpp) and the tests, so the tests render the programs that ship.
//
// SPDX-License-Identifier: MIT
//
// Every program leaves the screen's chord keys at Off, so loading one never starts a sound by itself.

#pragma once

#include "strumz_engine.h"
#include "strumz_params.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace smz {

struct KV { int p; float v; };
struct ProgDef { const char* name; std::vector<KV> kv; };

inline const std::vector<ProgDef>& programs()
{
    static const std::vector<ProgDef> list = {
        // The default: a soft organ chord, the plate running up and down in eighths, a rock beat and a vamping bass.
        { "Front Porch", {} },
        { "Dream Pop", { { kHarpVoice, 4 }, { kChordVoice, 2 }, { kPattern, 11 }, { kTempo, 84 }, { kAuto, 1 },
                         { kRate, 3 }, { kSustain, 104 }, { kVibrato, 1 }, { kChordTone, 46 }, { kAttack, 70 },
                         { kRelease, 90 }, { kDrumVol, 70 }, { kWidth, 120 } } },
        { "Lo-Fi Lullaby", { { kPattern, 5 }, { kTempo, 78 }, { kHarpVoice, 3 }, { kChordVoice, 4 }, { kAuto, 3 },
                             { kRate, 1 }, { kSustain, 88 }, { kHarpTone, 44 }, { kChordTone, 38 }, { kDrumVol, 76 },
                             { kBassVol, 88 } } },
        { "Bossa Sunset", { { kPattern, 6 }, { kTempo, 128 }, { kHarpVoice, 1 }, { kChordVoice, 1 }, { kKeys, 1 },
                            { kType, 3 }, { kAuto, 4 }, { kRate, 0 }, { kRoll, 30 }, { kChordVol, 66 },
                            { kSustain, 60 } } },
        { "Boom Bap Strum", { { kPattern, 9 }, { kTempo, 88 }, { kHarpVoice, 1 }, { kChordVoice, 4 }, { kAuto, 0 },
                              { kPadStrum, 1 }, { kRoll, 62 }, { kSwing, 50 }, { kDrumVol, 112 }, { kBassVol, 108 },
                              { kChordVol, 70 }, { kChordTone, 40 } } },
        { "Cartoon Shuffle", { { kPattern, 3 }, { kTempo, 132 }, { kHarpVoice, 2 }, { kChordVoice, 1 }, { kAuto, 1 },
                               { kRate, 1 }, { kBass, 2 }, { kSustain, 54 } } },
        { "Jazz Lounge", { { kPattern, 4 }, { kTempo, 116 }, { kKeys, 1 }, { kType, 4 }, { kProg, 4 }, { kBass, 2 },
                           { kHarpVoice, 4 }, { kChordVoice, 3 }, { kAuto, 4 }, { kRate, 0 }, { kChordVol, 76 },
                           { kChordTone, 52 } } },
        { "Disco Glitter", { { kPattern, 8 }, { kTempo, 120 }, { kHarpVoice, 5 }, { kChordVoice, 2 }, { kAuto, 1 },
                             { kRate, 3 }, { kHarpTone, 92 }, { kSustain, 46 }, { kSpan, 3 }, { kDrumVol, 104 } } },
        { "Chord Memory", { { kHold, 1 }, { kProg, 1 }, { kPattern, 1 }, { kTempo, 100 }, { kAuto, 3 }, { kRate, 1 } } },
        { "Twelve Bar", { { kProg, 5 }, { kHold, 1 }, { kPattern, 3 }, { kTempo, 112 }, { kBass, 2 }, { kHarpVoice, 1 },
                          { kChordVoice, 1 }, { kAuto, 4 }, { kRate, 0 } } },
        { "Campfire", { { kRhythm, 0 }, { kBass, 0 }, { kHarpVoice, 1 }, { kChordVol, 40 }, { kAuto, 0 },
                        { kPadStrum, 2 }, { kRoll, 70 }, { kSustain, 96 }, { kSpan, 2 } } },
        { "Toy Parade", { { kPattern, 10 }, { kTempo, 112 }, { kHarpVoice, 3 }, { kChordVoice, 4 }, { kAuto, 1 },
                          { kRate, 3 }, { kOctave, 1 }, { kSpan, 2 }, { kHarpTone, 90 } } },
        { "Harp Only", { { kRhythm, 0 }, { kBass, 0 }, { kChordVol, 0 }, { kAuto, 0 }, { kPadStrum, 0 },
                         { kSustain, 110 }, { kWidth, 110 } } },
        { "Choir Keys", { { kKeys, 2 }, { kChordVoice, 5 }, { kHarpVoice, 4 }, { kRhythm, 0 }, { kBass, 0 },
                          { kAuto, 1 }, { kRate, 3 }, { kTempo, 70 }, { kAttack, 84 }, { kRelease, 100 },
                          { kChordVol, 100 }, { kChordTone, 70 } } },
        { "Latin Night", { { kPattern, 7 }, { kTempo, 104 }, { kHarpVoice, 2 }, { kChordVoice, 1 }, { kAuto, 5 },
                           { kRate, 3 }, { kBass, 1 }, { kSpan, 3 } } },
        { "Slow Dance", { { kPattern, 2 }, { kTempo, 66 }, { kHarpVoice, 4 }, { kChordVoice, 2 }, { kAuto, 3 },
                          { kRate, 2 }, { kSustain, 100 }, { kVibrato, 1 }, { kAttack, 56 }, { kRelease, 84 } } },
        // Bent: the BENT board's bends, saved with the program.
        { "Bent: Dead Batteries", { { kBend, 1 }, { kBSag, 96 }, { kBDrift, 52 }, { kPattern, 1 }, { kTempo, 92 },
                                    { kChordTone, 44 } } },
        { "Bent: Broken Box", { { kBend, 1 }, { kBStutter, 90 }, { kBRatchet, 60 }, { kPattern, 9 }, { kTempo, 90 },
                                { kHarpVoice, 1 }, { kAuto, 1 }, { kRate, 3 } } },
        { "Bent: Glass Rain", { { kBend, 1 }, { kBPlate, 1 }, { kBRatchet, 84 }, { kHarpVoice, 3 }, { kChordVoice, 4 },
                                { kRhythm, 0 }, { kBass, 0 }, { kAuto, 5 }, { kRate, 3 }, { kSustain, 100 } } },
        { "Bent: Ring Circuit", { { kBend, 1 }, { kBCross, 100 }, { kBCrush, 70 }, { kPattern, 8 }, { kTempo, 118 },
                                  { kChordVoice, 2 }, { kHarpVoice, 5 }, { kAuto, 1 }, { kRate, 3 } } },
    };
    return list;
}

// A program's full set of plain values.
inline std::vector<float> programValues(const ProgDef& p)
{
    std::vector<float> v((size_t)kNumParams);
    for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = defaultValue(i);
    for (const KV& x : p.kv) v[(size_t)x.p] = x.v;
    return v;
}

// Plain parameter values -> engine settings (what the plugin does every block). The chord keys and the plate
// position are events, not settings: the plugin passes them to the engine itself.
inline Settings toSettings(const float* v)
{
    auto I = [&](int i) { return (int)std::lround(v[i]); };
    auto B = [&](int i) { return v[i] >= 0.5f; };
    auto C = [&](int i) { const ParamDef& d = paramDef(i); return std::clamp(I(i), (int)d.lo, (int)d.hi); };
    Settings s;
    s.level = v[kLevel]; s.harpVol = v[kHarpVol]; s.chordVol = v[kChordVol]; s.drumVol = v[kDrumVol]; s.bassVol = v[kBassVol];
    s.sustain = v[kSustain]; s.harpTone = v[kHarpTone]; s.chordTone = v[kChordTone]; s.roll = v[kRoll];
    s.swing = v[kSwing]; s.width = v[kWidth]; s.attack = v[kAttack]; s.release = v[kRelease];
    s.hold = B(kHold); s.vibrato = B(kVibrato);
    s.rhythm = C(kRhythm); s.pattern = C(kPattern); s.tempo = C(kTempo); s.bass = C(kBass);
    s.harpVoice = C(kHarpVoice); s.chordVoice = C(kChordVoice); s.autoMode = C(kAuto); s.rate = C(kRate);
    s.span = C(kSpan); s.keys = C(kKeys); s.type = C(kType); s.octave = C(kOctave); s.padStrum = C(kPadStrum);
    s.clock = C(kClock); s.prog = C(kProg);
    s.bend = B(kBend);
    s.bSag = v[kBSag]; s.bStutter = v[kBStutter]; s.bRatchet = v[kBRatchet]; s.bCross = v[kBCross];
    s.bCrush = v[kBCrush]; s.bDrift = v[kBDrift]; s.bPlate = C(kBPlate);
    return s;
}

}  // namespace smz
