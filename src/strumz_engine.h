// strumz_engine.h - Strumz's sound engine: chord keys, the strum plate (a harp run across the chord), the chord voice,
// a small rhythm box with auto bass, chord memory, and the BENT board's bends. No host or plugin code here, so the
// tests drive the same engine the plugin does.
//
// SPDX-License-Identifier: MIT
//
// Realtime: nothing here allocates, locks, logs or calls the system after construction. Wavetables are built in the
// constructor; prepare() only sets rates and filter coefficients (it may run on the audio thread, see Strumz.cpp).
// No per-sample transcendentals: oscillators read band-limited tables, envelopes are multipliers, and every exp/cos
// runs once per note, per block or per 16-sample chunk.

#pragma once

#include "strumz_tables.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace smz {

constexpr float kPi = 3.14159265358979f;
constexpr int kChunk = 16;            // modulation (vibrato, filter sweeps, the plate's position) is updated per chunk

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float n127(float v) { return clampf(v / 127.0f, 0.0f, 1.0f); }
inline float sq(float x) { return x * x; }
inline float midiHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

// Level knobs: square law, 100 = unity, 127 = +4.2 dB.
inline float volGain(float v) { return sq(clampf(v, 0.0f, 127.0f) / 100.0f); }
// Harp sustain: the time a pluck takes to fall by 1/e at middle C (seconds).
inline float sustainTau(float v) { return 0.05f * std::pow(90.0f, n127(v)); }
// Chord voice swell and fade (seconds).
inline float attackTime(float v) { return 0.002f * std::pow(1000.0f, n127(v)); }
inline float releaseTime(float v) { return 0.02f * std::pow(150.0f, n127(v)); }
// Gap between the strings of a pad strum or a Roll (seconds).
inline float rollTime(float v) { return 0.004f * std::pow(18.0f, n127(v)); }
// Swing: delay of the off steps, as a fraction of a step.
inline float swingAmount(float v) { return 0.42f * n127(v); }

// ---- noise --------------------------------------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                             // -1..1
};

// ---- band-limited wavetables ----------------------------------------------------------------------------------------
enum Wave { wSine, wPlate, wOrgan, wPipe, wReed, wSaw, wTri, wSquare, kNumWaves };
constexpr int kTabBits = 11;
constexpr int kTabSize = 1 << kTabBits;
constexpr int kLevels = 8;                     // level l holds harmonics up to 128 >> l

class Tables
{
public:
    Tables() : t_((size_t)kNumWaves * kLevels * (kTabSize + 1), 0.0f)
    {
        for (int w = 0; w < kNumWaves; ++w)
            for (int l = 0; l < kLevels; ++l)
            {
                float* tab = &t_[((size_t)w * kLevels + l) * (kTabSize + 1)];
                const int hmax = 128 >> l;
                double peak = 0.0;
                std::vector<double> acc(kTabSize, 0.0);
                for (int n = 1; n <= hmax; ++n)
                {
                    const double a = amp(w, n);
                    if (a == 0.0) continue;
                    for (int i = 0; i < kTabSize; ++i) acc[i] += a * std::sin(2.0 * 3.141592653589793 * n * i / kTabSize);
                }
                for (int i = 0; i < kTabSize; ++i) peak = std::max(peak, std::fabs(acc[i]));
                const double k = peak > 0.0 ? 1.0 / peak : 0.0;
                for (int i = 0; i < kTabSize; ++i) tab[i] = (float)(acc[i] * k);
                tab[kTabSize] = tab[0];
            }
    }
    const float* get(int w, int level) const { return &t_[((size_t)w * kLevels + level) * (kTabSize + 1)]; }
    // The level whose highest harmonic stays under ~18 kHz at fs = 44.1 / 48 kHz for a fundamental of hz.
    static int levelFor(float hz)
    {
        const float nmax = 18000.0f / std::max(hz, 1.0f);
        int l = 0;
        while (l < kLevels - 1 && (float)(128 >> l) > nmax) ++l;
        return l;
    }

private:
    static double amp(int w, int n)
    {
        switch (w)
        {
            case wSine: return n == 1 ? 1.0 : 0.0;
            case wPlate: return (n % 2 ? 1.0 : 0.32) / std::pow((double)n, 1.08);        // a hollow, twangy square-ish
            case wOrgan: return n % 2 ? 1.0 / std::pow((double)n, 1.45) : (n == 2 ? 0.18 : 0.0);   // soft square organ
            case wPipe: return n == 1 ? 1.0 : n == 2 ? 0.55 : n == 3 ? 0.22 : n == 4 ? 0.16 : n == 6 ? 0.06 : 0.0;
            case wReed: return std::fabs(std::sin(3.141592653589793 * n * 0.25)) / n;    // 25 % pulse
            case wSaw: return 1.0 / n;
            case wTri: return n % 2 ? (((n / 2) % 2) ? -1.0 : 1.0) / ((double)n * n) : 0.0;
            case wSquare: return n % 2 ? 1.0 / n : 0.0;
            default: return 0.0;
        }
    }
    std::vector<float> t_;
};

inline float readTab(const float* tab, uint32_t ph)
{
    const uint32_t i = ph >> (32 - kTabBits);
    const float f = (float)(ph & ((1u << (32 - kTabBits)) - 1u)) * (1.0f / (float)(1u << (32 - kTabBits)));
    return tab[i] + (tab[i + 1] - tab[i]) * f;
}

// ---- small filters --------------------------------------------------------------------------------------------------
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setBP(float fc, float q, float fs) { design(fc, q, fs, 0); }
    void setHP(float fc, float q, float fs) { design(fc, q, fs, 1); }
    void setLP(float fc, float q, float fs) { design(fc, q, fs, 2); }
    void design(float fc, float q, float fs, int type)
    {
        const float w = 2.0f * kPi * clampf(fc, 10.0f, 0.45f * fs) / fs;
        const float c = std::cos(w), s = std::sin(w), al = s / (2.0f * q), a0 = 1.0f + al;
        if (type == 0) { b0 = al / a0; b1 = 0.0f; b2 = -al / a0; }
        else if (type == 1) { b0 = (1.0f + c) * 0.5f / a0; b1 = -(1.0f + c) / a0; b2 = b0; }
        else { b0 = (1.0f - c) * 0.5f / a0; b1 = (1.0f - c) / a0; b2 = b0; }
        a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    }
    float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void clear() { z1 = z2 = 0.0f; }
    void flush() { if (std::fabs(z1) < 1e-15f) z1 = 0.0f; if (std::fabs(z2) < 1e-15f) z2 = 0.0f; }
};

// ---- what the plugin sets each block --------------------------------------------------------------------------------
struct Settings
{
    float level = 100, harpVol = 100, chordVol = 84, drumVol = 96, bassVol = 96, sustain = 70;
    float harpTone = 64, chordTone = 60, roll = 48, swing = 0, width = 90, attack = 12, release = 40;
    bool hold = false, vibrato = false;
    int rhythm = 1, pattern = 0, tempo = 96, bass = 1, harpVoice = 0, chordVoice = 0, autoMode = 3, rate = 1, span = 4;
    int keys = 0, type = 0, octave = 0, padStrum = 1, clock = 0, prog = 0;
    bool bend = false;
    float bSag = 0, bStutter = 0, bRatchet = 0, bCross = 0, bCrush = 0, bDrift = 0;
    int bPlate = 0;
};

struct TransportIn
{
    bool playing = false, ppqValid = false, tempoValid = false;
    double bpm = 120.0, ppq = 0.0, barStartPpq = 0.0;
};

enum Rhythm { kStop, kSync, kRun };
enum AutoMode { kAutoOff, kAutoUp, kAutoDown, kAutoUpDown, kAutoRoll, kAutoRandom };
enum Keys { kRows, kRootType, kHeld };

// ---- voices ---------------------------------------------------------------------------------------------------------
constexpr int kHarpVoices = 32;
constexpr int kChordVoices = 12;
constexpr int kKsLen = 2048;

struct HarpVoice
{
    bool active = false;
    int note = 0, type = 0;
    uint32_t stamp = 0;
    float hz = 0;
    uint32_t ph = 0, inc = 0, ph2 = 0, inc2 = 0, ph3 = 0, inc3 = 0;
    const float* tab = nullptr;
    const float* tab2 = nullptr;
    float amp = 0, ampMul = 1, atk = 1, atkInc = 1;
    float a2 = 0, a2Mul = 1, a3 = 0, a3Mul = 1;          // Glass's upper partials, Celeste's octave
    float lp1 = 0, lp2 = 0, g = 0.5f, gMul = 1, gMin = 0.02f;
    float idx = 0, idxMul = 1;                            // Bell: FM index
    float gl = 0.7f, gr = 0.7f;
    float detune = 1.0f;                                  // BENT Drift
    // Pluck (Karplus-Strong)
    int w = 0;
    float delay = 100, loopGain = 0.99f, prev = 0, ksDamp = 0.5f;
    float buf[kKsLen];
};

struct ChordVoice
{
    bool active = false, releasing = false;
    int note = 0;
    uint32_t ph = 0, inc = 0, ph2 = 0, inc2 = 0;
    const float* tab = nullptr;
    float env = 0, atkInc = 1, relMul = 0.99f, level = 0.15f, gl = 0.7f, gr = 0.7f, detune = 1.0f;
};

struct Pending { int note; float level, pan; int countdown; };   // BENT Ratchet's re-plucks

// ---- the engine -----------------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine() { (void)tables(); for (auto& v : harp_) std::memset(v.buf, 0, sizeof v.buf); prepare(48000.0f); reset(); }

    void prepare(float fs)
    {
        fs_ = fs > 1000.0f ? fs : 48000.0f;
        incScale_ = 4294967296.0 / fs_;
        // drums: fixed filters
        snareBp_.setBP(1900.0f, 0.8f, fs_);
        snareHp_.setHP(900.0f, 0.7f, fs_);
        hatHp_.setHP(7200.0f, 0.8f, fs_);
        hatBp_.setBP(10000.0f, 0.9f, fs_);
        rimHp_.setHP(2500.0f, 0.7f, fs_);
        bellBp_.setBP(2600.0f, 1.2f, fs_);
        for (int c = 0; c < 2; ++c) { form1_[c].setBP(640.0f, 4.0f, fs_); form2_[c].setBP(1100.0f, 5.0f, fs_); }
        bassLpG_ = 1.0f - std::exp(-2.0f * kPi * 650.0f / fs_);
        vibInc_ = (uint32_t)(5.6 * incScale_);
        harpRel_ = std::exp(-(float)kChunk / (0.15f * fs_));
        lastToneSet_ = -1.0f;
    }

    void reset()
    {
        for (auto& v : harp_) { v.active = false; v.lp1 = v.lp2 = v.prev = 0.0f; }
        for (auto& v : chordV_) v.active = false;
        for (auto& d : drum_) d = DrumState{};
        bass_ = BassState{};
        for (int c = 0; c < 2; ++c) { chLp1_[c] = chLp2_[c] = 0.0f; form1_[c].clear(); form2_[c].clear(); }
        snareBp_.clear(); snareHp_.clear(); hatHp_.clear(); hatBp_.clear(); rimHp_.clear(); bellBp_.clear();
        std::memset(held_, 0, sizeof held_);
        std::memset(stamp_, 0, sizeof stamp_);
        numHeld_ = 0;
        owner_ = 0; userActive_ = false; userRoot_ = -1; userMask_ = 0; heldLatch_ = 0;
        effRoot_ = -1; effMask_ = 0; harpRoot_ = -1; harpMask_ = 0; voicedRoot_ = -1; voicedMask_ = 0; voicedActive_ = false;
        running_ = false; locked_ = false; beat_ = 0.0; lastStep_ = INT64_MIN; lastStrum_ = INT64_MIN; tailBar_ = INT64_MIN;
        progBar0_ = 0; progIdx_ = 0; lastBar_ = INT64_MIN; prevStepInBar_ = 0;
        autoIdx_ = 0; autoDir_ = 1;
        roll_ = RollState{};
        numPending_ = 0;
        plateCount_ = 0; plateQuiet_ = 1 << 24; platePos_ = 0.0f; plateTarget_ = 0.0f; plateStep_ = 0.0f; plateCell_ = -1;
        wheelPos_ = -1.0f; wheelCell_ = -1;
        vibPh_ = 0; sag_ = 0.0f; wander_ = 0.0f; wanderTarget_ = 0.0f; wanderCount_ = 0;
        crushHold_ = 0; crushL_ = crushR_ = 0.0f;
        harpEnv_ = 0.0f; harpGain_ = 1.0f;
        drumMono_ = 0.0f;
        stampCounter_ = 1;
    }

    void set(const Settings& s)
    {
        const bool plateChange = s.span != s_.span || s.octave != s_.octave || s.bend != s_.bend || s.bPlate != s_.bPlate;
        const bool keyChange = s.keys != s_.keys || s.type != s_.type;
        const bool progChange = s.prog != s_.prog;
        const bool holdOff = s_.hold && !s.hold;
        s_ = s;
        s_.pattern = std::clamp(s_.pattern, 0, kNumPatterns - 1);
        s_.span = std::clamp(s_.span, 1, 4);
        s_.octave = std::clamp(s_.octave, -2, 1);
        if (keyChange && owner_ == 2) midiChordChanged(false);
        if (holdOff && owner_ == 2 && numHeld_ == 0) { userActive_ = false; heldLatch_ = 0; }
        if (progChange) { progIdx_ = 0; progBar0_ = curBar_; }
        if (plateChange) rebuildPlate();
        updateEffective(false);
        // chord bus tone: a 2-pole low-pass from about 500 Hz to 14 kHz
        if (s_.chordTone != lastToneSet_)
        {
            lastToneSet_ = s_.chordTone;
            const float fc = 500.0f * std::pow(28.0f, n127(s_.chordTone));
            chG_ = 1.0f - std::exp(-2.0f * kPi * fc / fs_);
        }
    }

    // ---- input ------------------------------------------------------------------------------------------------------
    void beginBlock(int n, const TransportIn& t)
    {
        tr_ = t;
        blockLen_ = std::max(1, n);
        blockPos_ = 0;
        plateStep_ = (plateTarget_ - platePos_) / (float)blockLen_;
    }

    // Where the plate is at the end of this block. silent = move there without plucking (a program change, a far jump).
    void setPlate(float pos01, bool silent)
    {
        pos01 = clampf(pos01, 0.0f, 1.0f);
        if (silent || plateCount_ == 0)
        {
            platePos_ = plateTarget_ = pos01;
            plateStep_ = 0.0f;
            plateCell_ = cellOf(pos01);
            return;
        }
        // A new touch somewhere else (the screen's pad jumps straight to the finger) sounds the string it lands on and
        // nothing in between. It is a new touch when the jump is over half the plate, or when the plate had been still
        // for a moment and the jump is 3 strings or more.
        if (pos01 == plateTarget_) return;
        const bool rested = plateQuiet_ >= (int)(fs_ * 0.08f);
        plateQuiet_ = 0;
        const int c0 = cellOf(platePos_), c1 = cellOf(pos01);
        const int jump = std::abs(c1 - c0);
        if (jump > plateCount_ / 2 + 1 || (rested && jump >= 3))
        {
            platePos_ = plateTarget_ = pos01;
            plateCell_ = c1;
            plateStep_ = 0.0f;
            pluckCell(c1, 1.0f);
            return;
        }
        plateTarget_ = pos01;
    }

    // Mod wheel (CC 1): a second finger on the same plate.
    void wheel(float pos01)
    {
        const int c1 = cellOf(pos01);
        if (wheelPos_ >= 0.0f && wheelCell_ >= 0 && c1 != wheelCell_ && std::abs(c1 - wheelCell_) <= plateCount_ / 2 + 1)
            strokeCells(wheelCell_, c1, 0.85f);
        wheelPos_ = pos01;
        wheelCell_ = c1;
    }

    void noteOn(int note, int vel)
    {
        if (note < 0 || note > 127) return;
        if (!held_[note]) ++numHeld_;
        const bool wasEmpty = numHeld_ == 1;
        held_[note] = true;
        stamp_[note] = ++stampCounter_;
        vel_ = clampf((float)vel / 127.0f, 0.05f, 1.0f);
        if (s_.keys == kHeld && s_.hold) heldLatch_ = (uint16_t)((wasEmpty ? 0 : heldLatch_) | (1u << (note % 12)));
        owner_ = 2;
        midiChordChanged(true);
    }

    void noteOff(int note)
    {
        if (note < 0 || note > 127 || !held_[note]) return;
        held_[note] = false;
        --numHeld_;
        if (owner_ != 2) return;
        if (numHeld_ == 0)
        {
            if (!s_.hold) { userActive_ = false; updateEffective(false); }
            return;
        }
        if (s_.keys == kHeld && s_.hold) return;   // a held chord keeps what you played
        midiChordChanged(false);
    }

    // CC 123 / 120: every key up and the rhythm stopped at once. CC 120 (all sound off) also cuts what still rings.
    void allNotesOff(bool soundOff = false)
    {
        std::memset(held_, 0, sizeof held_);
        numHeld_ = 0;
        heldLatch_ = 0;
        if (owner_ == 2) { userActive_ = false; updateEffective(false); }
        running_ = false; tailBar_ = INT64_MIN; bass_.gate = false;
        roll_.active = false; numPending_ = 0;
        if (soundOff)
        {
            for (auto& v : harp_) { v.active = false; v.lp1 = v.lp2 = v.prev = 0.0f; }
            for (auto& v : chordV_) v.active = false;
            for (auto& d : drum_) d.active = false;
            bass_.active = false; bass_.env = 0.0f;
        }
    }

    // The screen's chord keys: 0 = OFF (stops everything), 1..36 = a chord.
    void panelChord(int idx, bool strum)
    {
        if (idx <= 0)
        {
            owner_ = 0; userActive_ = false; heldLatch_ = 0;
            std::memset(held_, 0, sizeof held_); numHeld_ = 0;
            roll_.active = false;
            numPending_ = 0;
            running_ = false; tailBar_ = INT64_MIN; bass_.gate = false;   // instant off: the rhythm stops too
            updateEffective(false);
            return;
        }
        idx = std::min(idx, 36) - 1;
        static const int rowType[3] = { kMaj, kMin, kDom7 };
        owner_ = 1;
        vel_ = 0.85f;
        setUserChord(idx % 12, kTypeMask[rowType[idx / 12]], strum);
    }

    // ---- render -------------------------------------------------------------------------------------------------------
    void render(float* outL, float* outR, int n)
    {
        int done = 0;
        while (done < n)
        {
            const int len = std::min(kChunk, n - done);
            chunk(outL + done, outR + done, len);
            done += len;
            blockPos_ += len;
        }
    }

    // ---- read-outs for the tests ----------------------------------------------------------------------------------
    int plateCount() const { return plateCount_; }
    int plateNote(int i) const { return plateNotes_[i]; }
    int activeHarpVoices() const { int c = 0; for (const auto& v : harp_) c += v.active; return c; }
    int activeChordVoices() const { int c = 0; for (const auto& v : chordV_) c += v.active && !v.releasing; return c; }
    bool running() const { return running_; }
    int effectiveRoot() const { return effRoot_; }
    uint16_t effectiveMask() const { return effMask_; }
    bool chordActive() const { return userActive_; }
    uint32_t plucks() const { return plucks_; }
    uint32_t drumHits(int d) const { return drumHits_[d]; }
    uint32_t bassNotes() const { return bassNotes_; }
    int lastBassNote() const { return bass_.note; }
    static int noteOfRoot(int pc) { return 28 + ((pc - 4 + 12) % 12); }

private:
    struct DrumState
    {
        bool active = false;
        uint32_t ph = 0, inc = 0, ph2 = 0;
        float amp = 0, ampMul = 1, sweep = 0, sweepMul = 1, noise = 0, noiseMul = 1, vel = 1;
        uint32_t mph[6] = { 0, 0, 0, 0, 0, 0 };
    };
    struct BassState
    {
        bool active = false, gate = false;
        int note = -1;
        uint32_t ph = 0, inc = 0;
        float env = 0, peak = 0.5f, gateLeft = 0, lp = 0;
        const float* tab = nullptr;
    };
    struct RollState
    {
        bool active = false;
        int idx = 0, dir = 1, left = 0;
        float countdown = 0, interval = 0, level = 0.8f;
    };

    // ---- chords ----------------------------------------------------------------------------------------------------
    static uint16_t rotl(uint16_t m, int r) { r = ((r % 12) + 12) % 12; return (uint16_t)(((m << r) | (m >> (12 - r))) & 0xFFF); }

    void midiChordChanged(bool fromNoteOn)
    {
        // the most recent key still down decides the root
        int last = -1;
        uint32_t best = 0;
        for (int k = 0; k < 128; ++k)
            if (held_[k] && stamp_[k] > best) { best = stamp_[k]; last = k; }
        if (last < 0)
        {
            if (s_.keys == kHeld && s_.hold && heldLatch_) { /* keep */ }
            return;
        }
        int root = last % 12;
        uint16_t rel = 0;
        if (s_.keys == kRows)
        {
            bool row[3] = { false, false, false };
            for (int k = 0; k < 128; ++k)
                if (held_[k] && k % 12 == root) row[(int)(((floorDiv(k - 36, 12) % 3) + 3) % 3)] = true;
            rel = kTypeMask[rowsType(row[0], row[1], row[2])];
        }
        else if (s_.keys == kRootType)
        {
            rel = kTypeMask[std::clamp(s_.type, 0, kNumTypes - 1)];
        }
        else
        {
            uint16_t abs = 0;
            int low = 128;
            for (int k = 0; k < 128; ++k)
                if (held_[k]) { abs = (uint16_t)(abs | (1u << (k % 12))); low = std::min(low, k); }
            if (s_.hold) abs = (uint16_t)(abs | heldLatch_);
            root = low % 12;
            rel = rotl(abs, -root);
        }
        setUserChord(root, rel, fromNoteOn);
    }

    void setUserChord(int root, uint16_t rel, bool fresh)
    {
        const bool same = userActive_ && root == userRoot_ && rel == userMask_;
        userRoot_ = root;
        userMask_ = rel;
        userActive_ = true;
        if (!same || fresh)
        {
            progIdx_ = 0;
            progBar0_ = running_ ? curBar_ + (curStepInBar_ > 0 ? 1 : 0) : 0;
            if (!running_) progBar0_ = 0;
        }
        updateEffective(fresh && !same);
        if (fresh && s_.padStrum != 0) startRoll(s_.padStrum == 1 ? 1 : -1, -1, 0.55f + 0.45f * vel_);
        if (fresh && s_.bend) sag_ = std::min(1.0f, sag_ + 0.3f * n127(s_.bSag));
    }

    // The chord that sounds now: yours, or the bar's chord of the progression built on yours.
    void updateEffective(bool /*fresh*/)
    {
        int root = userRoot_;
        uint16_t rel = userMask_;
        if (userRoot_ >= 0 && s_.prog > 0 && running_)
        {
            const Progression& p = progression(s_.prog);
            const ProgStep st = p.step[((progIdx_ % p.len) + p.len) % p.len];
            root = (userRoot_ + st.offset) % 12;
            if (st.type >= 0) rel = kTypeMask[st.type];
        }
        const bool changed = root != effRoot_ || rel != effMask_;
        effRoot_ = root;
        effMask_ = rel;
        if (root >= 0 && (changed || harpRoot_ < 0))
        {
            harpRoot_ = root;
            harpMask_ = rel;
            rebuildPlate();
        }
        voiceChord();
    }

    // Chord voice: each chord tone placed between F3 and E4, common tones keep sounding.
    void voiceChord()
    {
        const bool active = userActive_ && effRoot_ >= 0;
        if (active == voicedActive_ && effRoot_ == voicedRoot_ && effMask_ == voicedMask_ && s_.chordVoice == voicedVoice_) return;
        voicedActive_ = active; voicedRoot_ = effRoot_; voicedMask_ = effMask_; voicedVoice_ = s_.chordVoice;
        int want[12];
        int nw = 0;
        if (active)
        {
            const uint16_t abs = rotl(effMask_, effRoot_);
            for (int pc = 0; pc < 12; ++pc)
                if (abs & (1u << pc)) want[nw++] = 53 + ((pc - 5 + 12) % 12);
        }
        // release voices whose note is not wanted any more
        for (auto& v : chordV_)
        {
            if (!v.active || v.releasing) continue;
            bool keep = false;
            for (int i = 0; i < nw; ++i) keep = keep || want[i] == v.note;
            if (!keep) startChordRelease(v);
        }
        for (int i = 0; i < nw; ++i)
        {
            bool have = false;
            for (auto& v : chordV_) have = have || (v.active && !v.releasing && v.note == want[i]);
            if (!have) startChordVoice(want[i], i, nw);
        }
    }

    void startChordRelease(ChordVoice& v)
    {
        v.releasing = true;
        v.relMul = std::exp(-1.0f / (releaseTime(s_.release) * fs_));
    }

    void startChordVoice(int note, int k, int n)
    {
        ChordVoice* v = nullptr;
        for (auto& c : chordV_) if (!c.active) { v = &c; break; }
        if (!v)   // all busy: take the quietest releasing voice
        {
            float lo = 2.0f;
            for (auto& c : chordV_) if (c.releasing && c.env < lo) { lo = c.env; v = &c; }
            if (!v) return;
        }
        static const int waveOf[6] = { wOrgan, wReed, wSaw, wPipe, wTri, wSaw };
        const int voice = std::clamp(s_.chordVoice, 0, 5);
        const float hz = midiHz((float)note);
        v->active = true; v->releasing = false;
        v->note = note;
        v->tab = tables().get(waveOf[voice], Tables::levelFor(hz * 1.02f));
        v->inc = (uint32_t)(hz * incScale_);
        const bool two = voice == 2 || voice == 5;
        v->inc2 = two ? (uint32_t)(hz * 1.0062f * incScale_) : 0;
        v->ph = rng_.next(); v->ph2 = rng_.next();
        v->env = 0.0f;
        v->atkInc = 1.0f / (attackTime(s_.attack) * fs_);
        static const float lev[6] = { 0.16f, 0.17f, 0.24f, 0.18f, 0.17f, 0.3f };
        v->level = lev[voice] * (0.7f + 0.3f * vel_);
        const float spread = n127(s_.width) * 0.5f;
        const float pan = n > 1 ? ((float)k / (float)(n - 1) * 2.0f - 1.0f) * spread * ((k % 2) ? -1.0f : 1.0f) : 0.0f;
        v->gl = std::cos((pan + 1.0f) * kPi * 0.25f);
        v->gr = std::sin((pan + 1.0f) * kPi * 0.25f);
        v->detune = 1.0f;
        if (s_.bend && s_.bDrift > 0.0f) v->detune = 1.0f + 0.00058f * 30.0f * n127(s_.bDrift) * brng_.bi();
    }

    // ---- the plate --------------------------------------------------------------------------------------------------
    void rebuildPlate()
    {
        plateCount_ = 0;
        if (harpRoot_ < 0) { plateCell_ = -1; return; }
        uint16_t rel = harpMask_;
        if (s_.bend && s_.bPlate == 1) rel = (uint16_t)(rel | (1u << 2) | (1u << 9));
        if (s_.bend && s_.bPlate == 2) rel = 0xFFF;
        const uint16_t abs = rotl(rel, harpRoot_);
        const int base = 48 + 12 * s_.octave;
        const int top = base + 12 * s_.span;
        for (int nt = base; nt <= top && plateCount_ < kMaxPlate; ++nt)
            if (abs & (1u << (nt % 12))) plateNotes_[plateCount_++] = nt;
        plateCell_ = cellOf(platePos_);
        wheelCell_ = wheelPos_ >= 0.0f ? cellOf(wheelPos_) : -1;
        if (roll_.active) roll_.idx = std::min(roll_.idx, plateCount_ - 1);
    }

    int cellOf(float p) const
    {
        if (plateCount_ <= 0) return -1;
        return std::clamp((int)(p * (float)plateCount_), 0, plateCount_ - 1);
    }

    float panOf(int cell) const
    {
        if (plateCount_ <= 1) return 0.0f;
        return ((float)cell / (float)(plateCount_ - 1) * 2.0f - 1.0f) * 0.6f * n127(s_.width);
    }

    void strokeCells(int c0, int c1, float level)
    {
        if (c0 < 0 || c1 < 0 || c0 == c1) return;
        const int dir = c1 > c0 ? 1 : -1;
        int count = 0;
        for (int c = c0 + dir; count < 48; c += dir, ++count)
        {
            pluckCell(c, level);
            if (c == c1) break;
        }
    }

    void pluckCell(int cell, float level)
    {
        if (cell < 0 || cell >= plateCount_) return;
        pluck(plateNotes_[cell], level, panOf(cell));
    }

    void pluck(int note, float level, float pan)
    {
        if (s_.bend && s_.bRatchet > 0.0f)
        {
            const float x = n127(s_.bRatchet);
            const int extra = (int)(x * 3.0f + brng_.uni() * x * 1.5f);
            const float gap = (0.045f - 0.025f * x) * fs_;
            for (int k = 1; k <= extra && numPending_ < kMaxPending; ++k)
                pending_[numPending_++] = Pending{ note, level * std::pow(0.62f, (float)k), pan, (int)(gap * (float)k) };
        }
        triggerHarp(note, level, pan);
    }

    void triggerHarp(int note, float level, float pan)
    {
        ++plucks_;
        // the same string plucked again keeps its voice; else a free voice, else the quietest
        HarpVoice* v = nullptr;
        for (auto& h : harp_) if (h.active && h.note == note) { v = &h; break; }
        if (!v) for (auto& h : harp_) if (!h.active) { v = &h; break; }
        if (!v)
        {
            float lo = 1e9f;
            for (auto& h : harp_) if (h.amp < lo) { lo = h.amp; v = &h; }
        }
        if (!v) return;
        const bool retrig = v->active && v->note == note;
        const int type = std::clamp(s_.harpVoice, 0, 5);
        float detune = 1.0f;
        if (s_.bend && s_.bDrift > 0.0f)
        {
            const float x = n127(s_.bDrift);
            detune = 1.0f + 0.00058f * 60.0f * x * brng_.bi();
            if (brng_.uni() < 0.22f * x) detune *= brng_.uni() < 0.5f ? 0.5f : 2.0f;
        }
        const float hz = midiHz((float)note) * detune;
        const float tone = n127(s_.harpTone);
        const float tau = sustainTau(s_.sustain) * std::pow(261.6f / hz, 0.3f);
        v->active = true;
        v->note = note;
        v->type = type;
        v->hz = hz;
        v->detune = 1.0f;
        v->stamp = ++stampCounter_;
        v->gl = std::cos((pan + 1.0f) * kPi * 0.25f);
        v->gr = std::sin((pan + 1.0f) * kPi * 0.25f);
        v->inc = (uint32_t)(hz * incScale_);
        v->ampMul = std::exp(-1.0f / (tau * fs_));
        v->atkInc = 1.0f / (0.0015f * fs_);
        if (!retrig) { v->atk = 0.0f; v->lp1 = v->lp2 = 0.0f; v->ph = 0; }
        const float peak = 0.155f * level * std::pow(hz / 261.6f, 0.14f);   // high strings a touch louder: the plate's
                                                                          // stereo halves come out even
        switch (type)
        {
            case 0:   // Plate: the hollow square-ish tone through a closing low-pass
            case 5:   // Synth: two saws a few cents apart through the same sweep
            {
                v->tab = tables().get(type == 0 ? wPlate : wSaw, Tables::levelFor(hz));
                if (type == 5) { v->tab2 = v->tab; v->inc2 = (uint32_t)(hz * 1.008f * incScale_); if (!retrig) v->ph2 = rng_.next(); }
                const float f0 = std::min(0.42f * fs_, hz * (3.0f + 22.0f * tone * tone) + 400.0f);
                const float f1 = std::min(f0, hz * 1.6f + 200.0f);
                v->g = std::min(0.95f, 2.0f * kPi * f0 / fs_);
                v->gMin = std::min(0.95f, 2.0f * kPi * f1 / fs_);
                v->gMul = std::exp(-(float)kChunk / ((0.05f + 0.25f * (1.0f - tone)) * tau * fs_ + 1.0f));
                v->amp = peak * (type == 5 ? 1.15f : 1.0f);
                break;
            }
            case 1:   // Pluck: a plucked string (Karplus-Strong)
            {
                float d = fs_ / hz;
                while (d > (float)(kKsLen - 4)) d *= 0.5f;
                v->delay = d - 0.5f;
                v->loopGain = std::exp(-1.0f / (hz * tau * 1.2f));
                v->ksDamp = 0.5f;
                // excitation: a noise burst, brighter with Tone, the pick position thins the low end
                const int len = std::min(kKsLen - 1, (int)d + 2);
                float lp = 0.0f;
                const float a = 0.15f + 0.8f * tone;
                for (int i = 0; i < kKsLen; ++i) v->buf[i] = 0.0f;
                for (int i = 0; i < len; ++i) { lp += a * (rng_.bi() - lp); v->buf[i] = lp; }
                v->w = len;
                v->prev = 0.0f;
                v->amp = peak * 2.6f * std::pow(hz / 261.6f, 0.22f);   // the loop's own filter dulls high strings faster
                v->ampMul = 1.0f;
                v->atk = 1.0f;
                break;
            }
            case 2:   // Bell: two-operator FM, the index falls fast
            {
                v->tab = tables().get(wSine, 0);
                v->inc2 = (uint32_t)(hz * 3.5f * incScale_);
                if (!retrig) v->ph2 = 0;
                v->idx = 0.6f + 2.4f * tone;
                v->idxMul = std::exp(-(float)kChunk / (0.12f * fs_));
                v->amp = peak * 0.9f;
                break;
            }
            case 3:   // Glass: a struck bar, three inharmonic partials
            {
                v->tab = tables().get(wSine, 0);
                v->inc2 = (uint32_t)(hz * 2.756f * incScale_);
                v->inc3 = (uint32_t)(hz * 5.404f * incScale_);
                if (!retrig) { v->ph2 = 0; v->ph3 = 0; }
                v->a2 = 0.25f + 0.35f * tone;
                v->a3 = 0.08f + 0.25f * tone;
                v->a2Mul = std::exp(-1.0f / (tau * 0.45f * fs_));
                v->a3Mul = std::exp(-1.0f / (tau * 0.2f * fs_));
                v->amp = peak * 0.8f;
                break;
            }
            default:  // Celeste: sine and a soft octave, a slow beating pair
            {
                v->tab = tables().get(wSine, 0);
                v->inc2 = (uint32_t)(hz * 2.003f * incScale_);
                v->inc3 = (uint32_t)(hz * 1.0035f * incScale_);
                if (!retrig) { v->ph2 = 0; v->ph3 = rng_.next(); }
                v->a2 = 0.1f + 0.35f * tone;
                v->a2Mul = std::exp(-1.0f / (tau * 0.5f * fs_));
                v->amp = peak * 0.75f;
                break;
            }
        }
        if (s_.bend && s_.bSag > 0.0f) sag_ = std::min(1.0f, sag_ + 0.07f * n127(s_.bSag));
    }

    void startRoll(int dir, int count, float level)
    {
        if (plateCount_ <= 0) return;
        roll_.active = true;
        roll_.dir = dir;
        roll_.idx = dir > 0 ? 0 : plateCount_ - 1;
        roll_.left = count < 0 ? plateCount_ : std::min(count, plateCount_);
        roll_.interval = rollTime(s_.roll) * fs_;
        roll_.countdown = 0.0f;
        roll_.level = level;
    }

    // ---- clock and steps ----------------------------------------------------------------------------------------------
    double bpmNow() const
    {
        if (s_.clock == 0 && tr_.tempoValid && tr_.bpm >= 20.0 && tr_.bpm <= 400.0) return tr_.bpm;
        return (double)std::clamp(s_.tempo, 40, 240);
    }

    static int64_t floorDiv(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

    void clockChunk(int len)
    {
        const Pattern& pat = pattern(s_.pattern);
        const int spb = pat.spb;
        const int barSteps = spb * pat.beats;
        const double bpm = bpmNow();
        const bool lockNow = s_.clock == 0 && tr_.playing && tr_.ppqValid;
        const bool want = userActive_ || s_.rhythm == kRun;
        if (lockNow)
        {
            if (!locked_) { locked_ = true; lastStep_ = INT64_MIN; lastStrum_ = INT64_MIN; lastBar_ = INT64_MIN; }
            beat_ = tr_.ppq + (double)blockPos_ * bpm / (60.0 * fs_);
            barStartStep_ = (int64_t)std::floor(tr_.barStartPpq * spb + 1e-9);
            if (want) { if (!running_) { running_ = true; progBar0_ = curBar_; } tailBar_ = INT64_MIN; }
        }
        else
        {
            if (locked_) { locked_ = false; running_ = false; tailBar_ = INT64_MIN; bass_.gate = false; }
            barStartStep_ = 0;
            if (want && !running_)
            {
                running_ = true; beat_ = 0.0; lastStep_ = INT64_MIN; lastStrum_ = INT64_MIN; lastBar_ = INT64_MIN;
                progBar0_ = 0; progIdx_ = 0; autoIdx_ = 0; autoDir_ = 1; tailBar_ = INT64_MIN;
            }
        }
        if (running_)
        {
            if (!want && tailBar_ == INT64_MIN) tailBar_ = curBar_;
            if (want) tailBar_ = INT64_MIN;
            // steps (with swing on the off steps of a sixteenth grid)
            const float sw = spb == 4 ? clampf(swingAmount(s_.swing) + pat.swing, 0.0f, 0.45f) : 0.0f;
            const double x = beat_ * spb + 1e-9;
            int64_t s0 = (int64_t)std::floor(x);
            if ((s0 & 1) && (x - (double)s0) < sw) s0 -= 1;
            if (s0 != lastStep_)
            {
                lastStep_ = s0;
                const int64_t rel = s0 - barStartStep_;
                const int64_t bar = floorDiv(rel, barSteps);
                const int sib = (int)(rel - bar * barSteps);
                curBar_ = bar;
                curStepInBar_ = sib;
                if (tailBar_ != INT64_MIN && bar > tailBar_)
                {
                    running_ = false; tailBar_ = INT64_MIN; bass_.gate = false;
                }
                else
                {
                    if (bar != lastBar_) { lastBar_ = bar; onBar(bar); }
                    onStep(sib, spb, barSteps, bpm);
                }
            }
            // auto strum on its own grid
            if (running_ && s_.autoMode != kAutoOff && userActive_)
            {
                static const int per[5] = { 1, 2, 3, 4, 6 };
                const int r = per[std::clamp(s_.rate, 0, 4)];
                const float asw = (r == 2 || r == 4) ? clampf(swingAmount(s_.swing) + pat.swing, 0.0f, 0.45f) : 0.0f;
                const double y = beat_ * r + 1e-9;
                int64_t a0 = (int64_t)std::floor(y);
                if ((a0 & 1) && (y - (double)a0) < asw) a0 -= 1;
                if (a0 != lastStrum_)
                {
                    lastStrum_ = a0;
                    onAutoStep((a0 % r) == 0, bpm, r);
                }
            }
            if (!lockNow && running_) beat_ += (double)len * bpm / (60.0 * fs_);
        }
    }

    void onBar(int64_t bar)
    {
        if (s_.prog > 0 && userRoot_ >= 0)
        {
            progIdx_ = (int)(bar - progBar0_);
            if (progIdx_ < 0) progIdx_ = 0;
            updateEffective(false);
        }
    }

    void onStep(int sib, int spb, int barSteps, double bpm)
    {
        const Pattern& pat = pattern(s_.pattern);
        int ds = sib;
        bool ratchetDrums = false;
        if (s_.bend && s_.bStutter > 0.0f)
        {
            const float x = n127(s_.bStutter);
            if (brng_.uni() < 0.45f * x) ds = prevStepInBar_;          // the clock hiccups: the last step again
            ratchetDrums = brng_.uni() < 0.3f * x;
        }
        prevStepInBar_ = ds;
        const double stepSec = 60.0 / (bpm * spb);
        if (s_.rhythm != kStop)
        {
            for (int d = 0; d < kNumDrums; ++d)
            {
                const char* str = pat.drum[d];
                if (!str) continue;
                const char c = str[ds];
                if (c == '.' || c == 0) continue;
                const float vel = c == 'X' ? 1.0f : (c == 'x' ? 0.78f : 0.42f);
                hitDrum(d, vel);
                if (ratchetDrums && d != kKick) ratchet_[d] = (int)(stepSec * 0.5 * fs_);
            }
        }
        // auto bass
        if (s_.bass != 0 && userActive_ && effRoot_ >= 0)
        {
            int deg = -1;
            double gateSteps = 1.0;
            if (s_.bass == 1)
            {
                const char* b = pat.bass;
                const char c = b[ds];
                if (c != '.' && c != 0)
                {
                    deg = c;
                    int k = 1;
                    while (k < barSteps && b[(ds + k) % barSteps] == '.') ++k;
                    gateSteps = (double)k * 0.92;
                }
            }
            else if (ds % spb == 0)
            {
                const int beatIdx = ds / spb;
                static const char walk4[4] = { 'R', '3', '5', 'A' };
                static const char walk3[3] = { 'R', '3', '5' };
                deg = pat.beats == 3 ? walk3[beatIdx % 3] : walk4[beatIdx % 4];
                gateSteps = spb * 0.9;
            }
            if (deg >= 0) playBass(deg, gateSteps * stepSec);
        }
    }

    int interval(char deg) const
    {
        const uint16_t m = effMask_;
        switch (deg)
        {
            case '3': return (m & (1u << 4)) ? 4 : (m & (1u << 3)) ? 3 : (m & (1u << 5)) ? 5 : 2;
            case '5': return (m & (1u << 7)) ? 7 : (m & (1u << 6)) ? 6 : (m & (1u << 8)) ? 8 : 7;
            case '6': return (m & (1u << 8)) && !(m & (1u << 7)) ? 8 : 9;
            case 'O': return 12;
            case 'b': return 10;
            default: return 0;
        }
    }

    void playBass(char deg, double gateSec)
    {
        int note;
        const int rootNote = noteOfRoot(effRoot_);
        if (deg == 'A')
        {
            // the walk's last beat leads into the next bar's root: a half step below it
            int nextRoot = effRoot_;
            if (s_.prog > 0 && userRoot_ >= 0)
            {
                const Progression& p = progression(s_.prog);
                const ProgStep st = p.step[((progIdx_ + 1) % p.len + p.len) % p.len];
                nextRoot = (userRoot_ + st.offset) % 12;
            }
            note = noteOfRoot(nextRoot) - 1;
            if (note < rootNote - 2) note += 12;
        }
        else note = rootNote + interval(deg);
        BassState& b = bass_;
        const float hz = midiHz((float)note);
        b.active = true;
        b.gate = true;
        b.note = note;
        b.inc = (uint32_t)(hz * incScale_);
        b.tab = tables().get(wTri, Tables::levelFor(hz));
        b.gateLeft = (float)(gateSec * fs_);
        b.peak = 0.42f;
        ++bassNotes_;
        if (s_.bend && s_.bSag > 0.0f) sag_ = std::min(1.0f, sag_ + 0.1f * n127(s_.bSag));
    }

    void onAutoStep(bool onBeat, double bpm, int perBeat)
    {
        if (plateCount_ <= 0) return;
        const float lev = onBeat ? 0.82f : 0.66f;
        switch (s_.autoMode)
        {
            case kAutoUp: pluckCell(autoIdx_ % plateCount_, lev); ++autoIdx_; break;
            case kAutoDown: pluckCell(plateCount_ - 1 - (autoIdx_ % plateCount_), lev); ++autoIdx_; break;
            case kAutoUpDown:
            {
                if (plateCount_ == 1) { pluckCell(0, lev); break; }
                const int per = 2 * (plateCount_ - 1);
                const int k = autoIdx_ % per;
                pluckCell(k < plateCount_ ? k : per - k, lev);
                ++autoIdx_;
                break;
            }
            case kAutoRoll:
            {
                // a quick strum over the middle of the plate, at most one beat long
                const double beatSec = 60.0 / bpm / perBeat;
                startRoll((autoIdx_++ % 2) ? -1 : 1, std::max(3, plateCount_ / 2), lev);
                roll_.idx = roll_.dir > 0 ? plateCount_ / 4 : std::min(plateCount_ - 1, plateCount_ / 4 + roll_.left - 1);
                roll_.interval = std::min(roll_.interval, (float)(beatSec * fs_ * 0.8 / std::max(1, roll_.left)));
                break;
            }
            case kAutoRandom: pluckCell((int)(rng_.uni() * (float)plateCount_) % plateCount_, lev); break;
            default: break;
        }
    }

    // ---- drums ------------------------------------------------------------------------------------------------------
    void hitDrum(int d, float vel)
    {
        ++drumHits_[d];
        DrumState& s = drum_[d];
        s.active = true;
        s.vel = vel;
        auto decay = [&](float sec) { return std::exp(-1.0f / (sec * fs_)); };
        switch (d)
        {
            case kKick:
                s.ph = 0; s.inc = (uint32_t)(48.0 * incScale_); s.sweep = (float)(150.0 * incScale_); s.sweepMul = decay(0.022f);
                s.amp = 0.82f * vel; s.ampMul = decay(0.19f); s.noise = 0.25f * vel; s.noiseMul = decay(0.0016f);
                if (s_.bend && s_.bSag > 0.0f) sag_ = std::min(1.0f, sag_ + 0.5f * n127(s_.bSag));
                break;
            case kSnare:
                s.ph = 0; s.inc = (uint32_t)(186.0 * incScale_); s.sweep = (float)(40.0 * incScale_); s.sweepMul = decay(0.01f);
                s.amp = 0.32f * vel; s.ampMul = decay(0.06f); s.noise = 0.5f * vel; s.noiseMul = decay(0.075f);
                break;
            case kRim:
                s.ph = 0; s.inc = (uint32_t)(1650.0 * incScale_); s.sweep = 0; s.sweepMul = 1;
                s.amp = 0.32f * vel; s.ampMul = decay(0.012f); s.noise = 0.2f * vel; s.noiseMul = decay(0.004f);
                break;
            case kHat:
                s.amp = 0.0f; s.noise = 0.3f * vel; s.noiseMul = decay(0.022f);
                drum_[kOpenHat].noise *= 0.02f;   // a closed hat chokes the open one
                break;
            case kOpenHat:
                s.amp = 0.0f; s.noise = 0.28f * vel; s.noiseMul = decay(0.16f);
                break;
            case kClave:
                s.ph = 0; s.inc = (uint32_t)(2480.0 * incScale_); s.sweep = 0; s.sweepMul = 1;
                s.amp = 0.36f * vel; s.ampMul = decay(0.03f); s.noise = 0.0f; s.noiseMul = 1;
                break;
            case kBell:
                s.ph = 0; s.ph2 = 0; s.inc = (uint32_t)(562.0 * incScale_); s.sweep = (float)(838.0 * incScale_);
                s.amp = 0.3f * vel; s.ampMul = decay(0.09f); s.noise = 0.0f; s.noiseMul = 1;
                break;
            default: break;
        }
    }

    void drumsChunk(float* dl, float* dr, int len)
    {
        const float* sine = tables().get(wSine, 0);
        const float* sqr = tables().get(wSquare, 3);
        static const double hatHz[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        const float hatPan = 0.18f * n127(s_.width), percPan = -0.16f * n127(s_.width);
        const float hl = std::cos((hatPan + 1.0f) * kPi * 0.25f) * 1.41421f, hr = std::sin((hatPan + 1.0f) * kPi * 0.25f) * 1.41421f;
        const float pl = std::cos((percPan + 1.0f) * kPi * 0.25f) * 1.41421f, pr = std::sin((percPan + 1.0f) * kPi * 0.25f) * 1.41421f;
        for (int d = 0; d < kNumDrums; ++d)
        {
            if (ratchet_[d] > 0)
            {
                ratchet_[d] -= len;
                if (ratchet_[d] <= 0) { ratchet_[d] = 0; hitDrum(d, drum_[d].vel * 0.7f); }
            }
        }
        for (int i = 0; i < len; ++i)
        {
            float center = 0.0f, hats = 0.0f, perc = 0.0f;
            DrumState& k = drum_[kKick];
            if (k.active)
            {
                center += readTab(sine, k.ph) * k.amp + rng_.bi() * k.noise;
                k.ph += k.inc + (uint32_t)k.sweep;
                k.sweep *= k.sweepMul; k.amp *= k.ampMul; k.noise *= k.noiseMul;
                if (k.amp < 1e-4f) k.active = false;
            }
            DrumState& s = drum_[kSnare];
            if (s.active)
            {
                const float nz = rng_.bi();
                center += readTab(sine, s.ph) * s.amp + (snareBp_.run(nz) * 1.6f + snareHp_.run(nz) * 0.5f) * s.noise;
                s.ph += s.inc + (uint32_t)s.sweep;
                s.sweep *= s.sweepMul; s.amp *= s.ampMul; s.noise *= s.noiseMul;
                if (s.amp < 1e-4f && s.noise < 1e-4f) s.active = false;
            }
            DrumState& r = drum_[kRim];
            if (r.active)
            {
                perc += readTab(sine, r.ph) * r.amp + rimHp_.run(rng_.bi()) * r.noise;
                r.ph += r.inc;
                r.amp *= r.ampMul; r.noise *= r.noiseMul;
                if (r.amp < 1e-4f) r.active = false;
            }
            DrumState& h = drum_[kHat];
            DrumState& o = drum_[kOpenHat];
            if (h.active || o.active)
            {
                // a metallic cluster of six square waves plus noise, high-passed
                float m = 0.0f;
                for (int j = 0; j < 6; ++j) { m += readTab(sqr, h.mph[j]); h.mph[j] += (uint32_t)(hatHz[j] * incScale_); }
                const float src = m * 0.12f + rng_.bi() * 0.5f;
                const float hp = hatHp_.run(src);
                const float shaped = hp + hatBp_.run(hp) * 0.6f;
                hats += shaped * (h.noise + o.noise);
                h.noise *= h.noiseMul; o.noise *= o.noiseMul;
                if (h.noise < 1e-4f) h.active = false;
                if (o.noise < 1e-4f) o.active = false;
            }
            DrumState& c = drum_[kClave];
            if (c.active)
            {
                perc += readTab(sine, c.ph) * c.amp;
                c.ph += c.inc;
                c.amp *= c.ampMul;
                if (c.amp < 1e-4f) c.active = false;
            }
            DrumState& b = drum_[kBell];
            if (b.active)
            {
                const float bx = readTab(sqr, b.ph) + readTab(sqr, b.ph2);
                perc += bellBp_.run(bx) * b.amp * 2.2f;
                b.ph += b.inc; b.ph2 += (uint32_t)b.sweep;
                b.amp *= b.ampMul;
                if (b.amp < 1e-4f) b.active = false;
            }
            dl[i] = 0.6f * (center + hats * hl + perc * pl);
            dr[i] = 0.6f * (center + hats * hr + perc * pr);
        }
        snareBp_.flush(); snareHp_.flush(); hatHp_.flush(); hatBp_.flush(); rimHp_.flush(); bellBp_.flush();
    }

    // ---- one chunk -------------------------------------------------------------------------------------------------------
    void chunk(float* outL, float* outR, int len)
    {
        // the plate: move along this chunk's slice of the block, plucking each string crossed
        if (plateStep_ != 0.0f)
        {
            const float to = (blockPos_ + len >= blockLen_) ? plateTarget_ : clampf(platePos_ + plateStep_ * (float)len, 0.0f, 1.0f);
            const int c1 = cellOf(to);
            if (c1 != plateCell_ && plateCell_ >= 0) strokeCells(plateCell_, c1, 1.0f);
            plateCell_ = c1;
            platePos_ = to;
            if (blockPos_ + len >= blockLen_) plateStep_ = 0.0f;
        }
        if (plateQuiet_ < (1 << 24)) plateQuiet_ += len;
        clockChunk(len);
        // pad strums and rolls
        if (roll_.active)
        {
            roll_.countdown -= (float)len;
            int guard = 0;
            while (roll_.active && roll_.countdown <= 0.0f && guard++ < 16)
            {
                if (roll_.left <= 0 || roll_.idx < 0 || roll_.idx >= plateCount_) { roll_.active = false; break; }
                pluckCell(roll_.idx, roll_.level);
                roll_.idx += roll_.dir;
                --roll_.left;
                roll_.countdown += std::max(1.0f, roll_.interval);
            }
        }
        // BENT Ratchet: the contact bounces
        for (int i = 0; i < numPending_;)
        {
            pending_[i].countdown -= len;
            if (pending_[i].countdown <= 0)
            {
                triggerHarp(pending_[i].note, pending_[i].level, pending_[i].pan);
                pending_[i] = pending_[--numPending_];
            }
            else ++i;
        }

        // modulation for this chunk
        float pitch = 1.0f;
        if (s_.vibrato)
        {
            const float lfo = readTab(tables().get(wSine, 0), vibPh_);
            pitch *= 1.0f + 0.0104f * lfo;          // about +-18 cents
        }
        vibPh_ += vibInc_ * (uint32_t)len;
        float gainMod = 1.0f;
        if (s_.bend)
        {
            const float sagX = n127(s_.bSag), drX = n127(s_.bDrift);
            sag_ *= std::exp(-(float)len / (0.28f * fs_));
            pitch *= 1.0f - 0.055f * sagX * sag_;
            gainMod = 1.0f - 0.4f * sagX * sag_;
            if (drX > 0.0f)
            {
                if (--wanderCount_ <= 0) { wanderCount_ = (int)(0.25f * fs_ / kChunk); wanderTarget_ = brng_.bi(); }
                wander_ += (wanderTarget_ - wander_) * 0.01f;
                pitch *= 1.0f + 0.0145f * drX * wander_;
            }
        }

        float hL[kChunk], hR[kChunk], cL[kChunk], cR[kChunk], dL[kChunk], dR[kChunk], bs[kChunk];
        std::memset(hL, 0, sizeof hL); std::memset(hR, 0, sizeof hR);
        std::memset(cL, 0, sizeof cL); std::memset(cR, 0, sizeof cR);
        harpChunk(hL, hR, len, pitch);
        levelHarp(hL, hR, len);
        chordChunk(cL, cR, len, pitch);
        drumsChunk(dL, dR, len);
        bassChunk(bs, len, s_.bend ? pitch : 1.0f);

        const float gh = volGain(s_.harpVol), gc = volGain(s_.chordVol), gd = volGain(s_.drumVol), gb = volGain(s_.bassVol);
        const float gm = 0.7f * volGain(s_.level) * gainMod;
        const bool cross = s_.bend && s_.bCross > 0.0f;
        const float cx = n127(s_.bCross);
        const bool crush = s_.bend && s_.bCrush > 0.0f;
        int hold = 1;
        float q = 0.0f;
        if (crush)
        {
            const float x = n127(s_.bCrush);
            hold = 1 + (int)(x * x * 20.0f);
            q = std::pow(2.0f, -(15.0f - 11.0f * x));
        }
        for (int i = 0; i < len; ++i)
        {
            float chL = cL[i], chR = cR[i];
            if (cross)
            {
                const float dm = dL[i] + dR[i];
                const float m = (1.0f - cx) + cx * clampf(dm * 5.0f, -2.0f, 2.0f);
                chL *= m; chR *= m;
            }
            float l = (hL[i] * gh + chL * gc + dL[i] * gd + bs[i] * gb) * gm;
            float r = (hR[i] * gh + chR * gc + dR[i] * gd + bs[i] * gb) * gm;
            if (crush)
            {
                if (crushHold_ <= 0)
                {
                    crushHold_ = hold;
                    crushL_ = std::floor(l / q + 0.5f) * q;
                    crushR_ = std::floor(r / q + 0.5f) * q;
                }
                --crushHold_;
                l = crushL_; r = crushR_;
            }
            outL[i] = softClip(l);
            outR[i] = softClip(r);
        }
    }

    // The harp bus leveler: a long strum sums a dozen strings at once. Above about -10 dBFS the bus is pulled down
    // (3:1, released over ~150 ms), so a fast strum stays as loud as it sounds, not as loud as its peaks add up.
    void levelHarp(float* L, float* R, int len)
    {
        float m = 0.0f;
        for (int i = 0; i < len; ++i) m = std::max(m, std::max(std::fabs(L[i]), std::fabs(R[i])));
        harpEnv_ = std::max(m, harpEnv_ * harpRel_);
        constexpr float T = 0.3f;
        const float target = harpEnv_ > T ? (T + (harpEnv_ - T) * 0.33f) / harpEnv_ : 1.0f;
        const float g0 = std::min(harpGain_, target), step = (target - g0) / (float)len;
        float g = g0;
        for (int i = 0; i < len; ++i) { g += step; L[i] *= g; R[i] *= g; }
        harpGain_ = target;
        if (harpEnv_ < 1e-9f) harpEnv_ = 0.0f;
    }

    static float softClip(float x)
    {
        const float a = std::fabs(x);
        if (a <= 0.8f) return x;
        const float t = (a - 0.8f) / 0.2f;
        const float y = 0.8f + 0.2f * t / (1.0f + t);
        return x < 0.0f ? -y : y;
    }

    void harpChunk(float* L, float* R, int len, float pitch)
    {
        for (auto& v : harp_)
        {
            if (!v.active) continue;
            float vl = 0.0f;
            const uint32_t inc = (uint32_t)((float)v.inc * pitch);
            switch (v.type)
            {
                case 0:
                case 5:
                {
                    const uint32_t inc2 = (uint32_t)((float)v.inc2 * pitch);
                    const float g = v.g;
                    for (int i = 0; i < len; ++i)
                    {
                        float x = readTab(v.tab, v.ph);
                        v.ph += inc;
                        if (v.type == 5) { x = 0.6f * (x + readTab(v.tab2, v.ph2)); v.ph2 += inc2; }
                        v.lp1 += g * (x - v.lp1);
                        v.lp2 += g * (v.lp1 - v.lp2);
                        v.atk = std::min(1.0f, v.atk + v.atkInc);
                        const float y = v.lp2 * v.amp * v.atk;
                        v.amp *= v.ampMul;
                        L[i] += y * v.gl; R[i] += y * v.gr;
                        vl = v.amp;
                    }
                    v.g = std::max(v.gMin, v.g * v.gMul);
                    break;
                }
                case 1:
                {
                    const float d = v.delay / pitch;
                    for (int i = 0; i < len; ++i)
                    {
                        float rp = (float)v.w - d;
                        while (rp < 0.0f) rp += (float)kKsLen;
                        const int i0 = (int)rp;
                        const float fr = rp - (float)i0;
                        const float a = v.buf[i0 & (kKsLen - 1)], b = v.buf[(i0 + 1) & (kKsLen - 1)];
                        const float y = a + (b - a) * fr;
                        const float s = (y + v.prev) * 0.5f * v.loopGain;
                        v.prev = y;
                        v.buf[v.w] = s;
                        v.w = (v.w + 1) & (kKsLen - 1);
                        const float o = s * v.amp;
                        L[i] += o * v.gl; R[i] += o * v.gr;
                    }
                    // the string's energy, measured coarsely, retires the voice once it has died away
                    float e = 0.0f;
                    for (int k = 1; k <= 8; ++k) e = std::max(e, std::fabs(v.buf[(v.w - k * 37) & (kKsLen - 1)]));
                    vl = e * v.amp;
                    if (std::fabs(v.prev) < 1e-20f) v.prev = 0.0f;
                    break;
                }
                case 2:
                {
                    const uint32_t inc2 = (uint32_t)((float)v.inc2 * pitch);
                    const float idxScale = v.idx * (4294967296.0f / (2.0f * kPi));
                    for (int i = 0; i < len; ++i)
                    {
                        const float m = readTab(v.tab, v.ph2);
                        const float x = readTab(v.tab, v.ph + (uint32_t)(int32_t)(m * idxScale));
                        v.ph += inc; v.ph2 += inc2;
                        v.atk = std::min(1.0f, v.atk + v.atkInc);
                        const float y = x * v.amp * v.atk;
                        v.amp *= v.ampMul;
                        L[i] += y * v.gl; R[i] += y * v.gr;
                    }
                    v.idx *= v.idxMul;
                    vl = v.amp;
                    break;
                }
                case 3:
                {
                    const uint32_t inc2 = (uint32_t)((float)v.inc2 * pitch), inc3 = (uint32_t)((float)v.inc3 * pitch);
                    for (int i = 0; i < len; ++i)
                    {
                        const float x = readTab(v.tab, v.ph) + v.a2 * readTab(v.tab, v.ph2) + v.a3 * readTab(v.tab, v.ph3);
                        v.ph += inc; v.ph2 += inc2; v.ph3 += inc3;
                        v.atk = std::min(1.0f, v.atk + v.atkInc);
                        const float y = x * v.amp * v.atk;
                        v.amp *= v.ampMul; v.a2 *= v.a2Mul; v.a3 *= v.a3Mul;
                        L[i] += y * v.gl; R[i] += y * v.gr;
                    }
                    vl = v.amp;
                    break;
                }
                default:
                {
                    const uint32_t inc2 = (uint32_t)((float)v.inc2 * pitch), inc3 = (uint32_t)((float)v.inc3 * pitch);
                    for (int i = 0; i < len; ++i)
                    {
                        const float x = 0.62f * (readTab(v.tab, v.ph) + readTab(v.tab, v.ph3)) + v.a2 * readTab(v.tab, v.ph2);
                        v.ph += inc; v.ph2 += inc2; v.ph3 += inc3;
                        v.atk = std::min(1.0f, v.atk + v.atkInc);
                        const float y = x * v.amp * v.atk;
                        v.amp *= v.ampMul; v.a2 *= v.a2Mul;
                        L[i] += y * v.gl; R[i] += y * v.gr;
                    }
                    vl = v.amp;
                    break;
                }
            }
            if (vl < 2e-5f) { v.active = false; v.lp1 = v.lp2 = 0.0f; }
        }
    }

    void chordChunk(float* L, float* R, int len, float pitch)
    {
        bool any = false;
        for (auto& v : chordV_)
        {
            if (!v.active) continue;
            any = true;
            const uint32_t inc = (uint32_t)((float)v.inc * pitch * v.detune);
            const uint32_t inc2 = (uint32_t)((float)v.inc2 * pitch * v.detune);
            for (int i = 0; i < len; ++i)
            {
                float x = readTab(v.tab, v.ph);
                v.ph += inc;
                if (inc2) { x = 0.62f * (x + readTab(v.tab, v.ph2)); v.ph2 += inc2; }
                if (v.releasing) v.env *= v.relMul;
                else if (v.env < 1.0f) v.env = std::min(1.0f, v.env + v.atkInc);
                const float y = x * v.env * v.level;
                L[i] += y * v.gl; R[i] += y * v.gr;
            }
            if (v.releasing && v.env < 1e-4f) v.active = false;
        }
        // the bus: Chord Tone's low-pass, and Choir's two vowel formants
        const bool choir = s_.chordVoice == 5;
        for (int c = 0; c < 2; ++c)
        {
            float* x = c ? R : L;
            float a = chLp1_[c], b = chLp2_[c];
            for (int i = 0; i < len; ++i)
            {
                a += chG_ * (x[i] - a);
                b += chG_ * (a - b);
                x[i] = choir ? b * 0.45f + form1_[c].run(b) * 1.5f + form2_[c].run(b) * 1.1f : b;
            }
            chLp1_[c] = std::fabs(a) < 1e-15f ? 0.0f : a;
            chLp2_[c] = std::fabs(b) < 1e-15f ? 0.0f : b;
            if (choir) { form1_[c].flush(); form2_[c].flush(); }
        }
        (void)any;
    }

    void bassChunk(float* out, int len, float pitch)
    {
        BassState& b = bass_;
        const float* sine = tables().get(wSine, 0);
        if (!b.active) { for (int i = 0; i < len; ++i) out[i] = 0.0f; b.lp = 0.0f; return; }
        const uint32_t inc = (uint32_t)((float)b.inc * pitch);
        const float atk = 1.0f / (0.004f * fs_);
        const float dec = std::exp(-1.0f / (0.25f * fs_));
        const float rel = std::exp(-1.0f / (0.035f * fs_));
        for (int i = 0; i < len; ++i)
        {
            const float x = 0.55f * readTab(b.tab, b.ph) + 0.6f * readTab(sine, b.ph);
            b.ph += inc;
            if (b.gate)
            {
                if (b.env < b.peak && b.gateLeft > 0) b.env = std::min(b.peak, b.env + atk * b.peak);
                b.env = 0.62f * b.peak + (b.env - 0.62f * b.peak) * dec;
                if (--b.gateLeft <= 0) b.gate = false;
            }
            else b.env *= rel;
            b.lp += bassLpG_ * (x * b.env - b.lp);
            out[i] = b.lp * 0.38f;
        }
        if (!b.gate && b.env < 1e-5f) { b.active = false; b.env = 0.0f; }
    }

    static const Tables& tables() { static const Tables t; return t; }

    static constexpr int kMaxPlate = 64;
    static constexpr int kMaxPending = 64;

    Settings s_{};
    TransportIn tr_{};
    float fs_ = 48000.0f;
    double incScale_ = 4294967296.0 / 48000.0;
    int blockLen_ = 1, blockPos_ = 0;

    HarpVoice harp_[kHarpVoices];
    ChordVoice chordV_[kChordVoices];
    DrumState drum_[kNumDrums];
    int ratchet_[kNumDrums] = {};
    BassState bass_{};
    Biquad snareBp_, snareHp_, hatHp_, hatBp_, rimHp_, bellBp_, form1_[2], form2_[2];
    float chLp1_[2] = {}, chLp2_[2] = {}, chG_ = 0.5f, lastToneSet_ = -1.0f, bassLpG_ = 0.1f;

    // keys and chords
    bool held_[128] = {};
    uint32_t stamp_[128] = {};
    uint32_t stampCounter_ = 1;
    int numHeld_ = 0;
    int owner_ = 0;                 // 0 none, 1 the screen's keys, 2 MIDI
    bool userActive_ = false;
    int userRoot_ = -1;
    uint16_t userMask_ = 0, heldLatch_ = 0;
    float vel_ = 0.85f;
    int effRoot_ = -1, harpRoot_ = -1, voicedRoot_ = -1, voicedVoice_ = -1;
    uint16_t effMask_ = 0, harpMask_ = 0, voicedMask_ = 0;
    bool voicedActive_ = false;

    // the plate
    int plateNotes_[kMaxPlate] = {};
    int plateCount_ = 0, plateCell_ = -1, wheelCell_ = -1;
    int plateQuiet_ = 1 << 24;          // samples since the plate last moved
    float platePos_ = 0, plateTarget_ = 0, plateStep_ = 0, wheelPos_ = -1;
    RollState roll_{};
    Pending pending_[kMaxPending] = {};
    int numPending_ = 0;
    int autoIdx_ = 0, autoDir_ = 1;

    // clock
    bool running_ = false, locked_ = false;
    double beat_ = 0.0;
    int64_t lastStep_ = INT64_MIN, lastStrum_ = INT64_MIN, lastBar_ = INT64_MIN, tailBar_ = INT64_MIN;
    int64_t curBar_ = 0, progBar0_ = 0, barStartStep_ = 0;
    int curStepInBar_ = 0, progIdx_ = 0, prevStepInBar_ = 0;

    // modulation and bends
    uint32_t vibPh_ = 0, vibInc_ = 0;
    float sag_ = 0, wander_ = 0, wanderTarget_ = 0;
    int wanderCount_ = 0;
    int crushHold_ = 0;
    float crushL_ = 0, crushR_ = 0;
    float harpEnv_ = 0, harpGain_ = 1, harpRel_ = 0.99f;
    float drumMono_ = 0;
    Rng rng_, brng_;

    // counters for the tests
    uint32_t plucks_ = 0, bassNotes_ = 0;
    uint32_t drumHits_[kNumDrums] = {};
};

}  // namespace smz
