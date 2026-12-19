// strumz_params.h - Strumz parameter list: ids, names, ranges, defaults and choice names in one table, shared by the
// plugin (src/Strumz.cpp), the tests and (through build/params.json) the skin.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and the Q-Links depend on it). Only ever append.
// House order: 0 = Level (the MPC nudges parameter 0 on load), then the play page, then the rest, BENT last.

#pragma once

namespace smz {

enum P
{
    // --- param 0: master level ------------------------------------------------------------------------------------
    kLevel,
    // --- PLAY: the strum plate, the chord keys, the four section levels, the harp's sustain, hold, the rhythm run ----
    kStrum,           // the strum plate: where your finger is, 0 = bottom string .. 127 = top string
    kChord,           // the chord keys on the screen: Off, 12 major, 12 minor, 12 seventh
    kHarpVol, kChordVol, kDrumVol, kBassVol,
    kSustain,         // how long a plucked harp note rings
    kHold,            // chord hold: a chord keeps sounding after you let go of its key
    kRhythm,          // Stop / Sync (starts with your first chord) / Run
    kPattern,         // the rhythm pattern
    kTempo,           // BPM for Free clock, and whenever the MPC gives no tempo
    kBass,            // auto bass: Off / Vamp (the pattern's bass line) / Walk
    // --- SOUND: the two voices -----------------------------------------------------------------------------------------
    kHarpVoice, kChordVoice, kHarpTone, kChordTone,
    kVibrato,
    // --- STRUM: strumming by itself, how keys make chords --------------------------------------------------------------
    kAuto,            // auto strum: Off / Up / Down / Up+Down / Roll / Random
    kRate,            // auto strum note value
    kSpan,            // plate span in octaves (1..4)
    kKeys,            // Rows / Root+Type / Held
    kType,            // the chord type in Root+Type mode
    kOctave,          // plate register: -2 .. +1 octaves
    kPadStrum,        // a new chord strums the plate by itself: Off / Up / Down
    kRoll,            // time between the strings of a pad strum or a Roll
    kSwing,
    kWidth,
    kClock,           // MPC (follow its tempo and lock to its play position) / Free (Tempo knob)
    kAttack, kRelease,// the chord voice's swell and fade
    kProg,            // chord memory: play a progression from the chord you hold, one chord a bar
    // --- BENT: the circuit-bent board, all inert while Bend is down -------------------------------------------------------
    kBSag, kBStutter, kBRatchet, kBCross, kBCrush, kBDrift, kBPlate, kBend,
    // --- appended in 0.2.1 ------------------------------------------------------------------------------------------
    kStrumX,          // where your finger is across the plate: the screen's XY pad needs a second value; no effect on sound
    kNumParams
};

enum class Kind { Float, Int, Choice, Bool };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float lo, hi, def;
    const char* const* choices;   // Choice only
    int numChoices;
};

static const char* const kChChord[] = {
    "Off",
    "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B",
    "Cm", "Dbm", "Dm", "Ebm", "Em", "Fm", "F#m", "Gm", "Abm", "Am", "Bbm", "Bm",
    "C7", "Db7", "D7", "Eb7", "E7", "F7", "F#7", "G7", "Ab7", "A7", "Bb7", "B7" };
static const char* const kChRhythm[] = { "Stop", "Sync", "Run" };
static const char* const kChPattern[] = { "Rock", "Rock 2", "Slow Rock", "Shuffle", "Swing", "Waltz", "Bossa", "Latin",
                                          "Disco", "Boom Bap", "March", "Ballad" };
static const char* const kChBass[] = { "Off", "Vamp", "Walk" };
static const char* const kChHarpVoice[] = { "Plate", "Pluck", "Bell", "Glass", "Celeste", "Synth" };
static const char* const kChChordVoice[] = { "Organ", "Reed", "Strings", "Pipe", "Mellow", "Choir" };
static const char* const kChAuto[] = { "Off", "Up", "Down", "Up+Down", "Roll", "Random" };
static const char* const kChRate[] = { "1/4", "1/8", "1/8T", "1/16", "1/16T" };
static const char* const kChKeys[] = { "Rows", "Root+Type", "Held" };
static const char* const kChType[] = { "Maj", "min", "7", "Maj7", "m7", "dim", "aug", "sus4", "sus2", "6", "m6", "9",
                                       "add9", "m7b5" };
static const char* const kChPadStrum[] = { "Off", "Up", "Down" };
static const char* const kChClock[] = { "MPC", "Free" };
static const char* const kChProg[] = { "Off", "I-V-vi-IV", "I-vi-IV-V", "I-IV-V-IV", "ii-V-I-VI", "12-Bar",
                                       "i-VI-III-VII", "i-iv-v-i", "I-bVII-IV-I" };
static const char* const kChPlate[] = { "Stock", "Ninths", "Chromatic" };

#define SMZ_N(a) (int)(sizeof(a) / sizeof(a[0]))

inline const ParamDef& paramDef(int i)
{
    static const ParamDef defs[kNumParams] = {
        { "level", "Level", Kind::Float, 0, 127, 100, nullptr, 0 },
        { "strum", "Strum", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "chord", "Chord", Kind::Choice, 0, SMZ_N(kChChord) - 1, 0, kChChord, SMZ_N(kChChord) },
        { "harpvol", "Harp Vol", Kind::Float, 0, 127, 100, nullptr, 0 },
        { "chordvol", "Chord Vol", Kind::Float, 0, 127, 84, nullptr, 0 },
        { "drumvol", "Drum Vol", Kind::Float, 0, 127, 96, nullptr, 0 },
        { "bassvol", "Bass Vol", Kind::Float, 0, 127, 96, nullptr, 0 },
        { "sustain", "Sustain", Kind::Float, 0, 127, 70, nullptr, 0 },
        { "hold", "Hold", Kind::Bool, 0, 1, 0, nullptr, 0 },
        { "rhythm", "Rhythm", Kind::Choice, 0, SMZ_N(kChRhythm) - 1, 1, kChRhythm, SMZ_N(kChRhythm) },
        { "pattern", "Pattern", Kind::Choice, 0, SMZ_N(kChPattern) - 1, 0, kChPattern, SMZ_N(kChPattern) },
        { "tempo", "Tempo", Kind::Int, 40, 240, 96, nullptr, 0 },
        { "bass", "Bass", Kind::Choice, 0, SMZ_N(kChBass) - 1, 1, kChBass, SMZ_N(kChBass) },
        { "harpvoice", "Harp Voice", Kind::Choice, 0, SMZ_N(kChHarpVoice) - 1, 0, kChHarpVoice, SMZ_N(kChHarpVoice) },
        { "chordvoice", "Chord Voice", Kind::Choice, 0, SMZ_N(kChChordVoice) - 1, 0, kChChordVoice, SMZ_N(kChChordVoice) },
        { "harptone", "Harp Tone", Kind::Float, 0, 127, 64, nullptr, 0 },
        { "chordtone", "Chord Tone", Kind::Float, 0, 127, 60, nullptr, 0 },
        { "vibrato", "Vibrato", Kind::Bool, 0, 1, 0, nullptr, 0 },
        { "auto", "Auto Strum", Kind::Choice, 0, SMZ_N(kChAuto) - 1, 3, kChAuto, SMZ_N(kChAuto) },
        { "rate", "Strum Rate", Kind::Choice, 0, SMZ_N(kChRate) - 1, 1, kChRate, SMZ_N(kChRate) },
        { "span", "Span", Kind::Int, 1, 4, 4, nullptr, 0 },
        { "keys", "Keys", Kind::Choice, 0, SMZ_N(kChKeys) - 1, 0, kChKeys, SMZ_N(kChKeys) },
        { "type", "Chord Type", Kind::Choice, 0, SMZ_N(kChType) - 1, 0, kChType, SMZ_N(kChType) },
        { "octave", "Octave", Kind::Int, -2, 1, 0, nullptr, 0 },
        { "padstrum", "Pad Strum", Kind::Choice, 0, SMZ_N(kChPadStrum) - 1, 1, kChPadStrum, SMZ_N(kChPadStrum) },
        { "roll", "Roll", Kind::Float, 0, 127, 48, nullptr, 0 },
        { "swing", "Swing", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "width", "Width", Kind::Float, 0, 127, 90, nullptr, 0 },
        { "clock", "Clock", Kind::Choice, 0, SMZ_N(kChClock) - 1, 0, kChClock, SMZ_N(kChClock) },
        { "attack", "Attack", Kind::Float, 0, 127, 12, nullptr, 0 },
        { "release", "Release", Kind::Float, 0, 127, 40, nullptr, 0 },
        { "prog", "Progression", Kind::Choice, 0, SMZ_N(kChProg) - 1, 0, kChProg, SMZ_N(kChProg) },
        { "b_sag", "Sag", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_stutter", "Stutter", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_ratchet", "Ratchet", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_cross", "Crosstalk", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_crush", "Crush", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_drift", "Drift", Kind::Float, 0, 127, 0, nullptr, 0 },
        { "b_plate", "Plate", Kind::Choice, 0, SMZ_N(kChPlate) - 1, 0, kChPlate, SMZ_N(kChPlate) },
        { "b_bend", "Bend", Kind::Bool, 0, 1, 0, nullptr, 0 },
        { "strumx", "Strum X", Kind::Float, 0, 127, 64, nullptr, 0 },
    };
    return defs[i];
}

inline float defaultValue(int i) { return paramDef(i).def; }

#undef SMZ_N

}  // namespace smz
