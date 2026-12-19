// DSP tests for src/strumz_engine.h and the factory programs in src/strumz_programs.h (no plugin framework).
// Build: python tools/run_tests.py (or tools/build_all.py). On Linux, tools/check_linux.sh runs it under ASan/UBSan.
//
// What it checks: Bend off is bit-identical whatever the bends say; the strum plate holds only the chord's notes, in the
// plate's range, for all 36 chord keys; a stroke plucks every string it crosses once, and a plucked string rings at its
// own pitch; the three key modes (Rows with row combinations, Root+Type, Held) make the right chords; Hold keeps a chord
// and the OFF key stops everything at once; the rhythm box keeps the tempo (free and locked to the MPC's clock) and
// Sync stops at the end of the bar; the auto bass plays chord tones and the walk leads into the next chord; chord
// memory steps through its progression a bar at a time; auto strum keeps its note value; common tones stay put
// between chords; a load moves the plate silently; block size does not change the sound; the default program moves on
// its own; every program finite, under full scale, not silent and balanced left / right; 44.1 / 48 / 96 kHz; a 30 s
// fuzz; and a CPU figure.
#include "strumz_engine.h"
#include "strumz_params.h"
#include "strumz_programs.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace smz;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static float FS = 44100.0f;   // the MPC's rate
using Sig = std::vector<float>;

static std::vector<float> values(std::initializer_list<KV> kv)
{
    std::vector<float> v((size_t)kNumParams);
    for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = defaultValue(i);
    for (const KV& x : kv) v[(size_t)x.p] = x.v;
    return v;
}

struct Run
{
    std::unique_ptr<Engine> e{ new Engine() };
    Sig L, R;
    TransportIn t;
    int block = 256;
    explicit Run(const std::vector<float>& v, float fs = FS)
    {
        e->prepare(fs);
        e->reset();
        e->set(toSettings(v.data()));
    }
    // render n samples, calling ev(at) at each block start (for events), with the block's transport
    template <class F> void go(int n, F ev)
    {
        const size_t base = L.size();
        L.resize(base + (size_t)n); R.resize(base + (size_t)n);
        for (int i = 0; i < n;)
        {
            const int m = std::min(block, n - i);
            ev((int)base + i);
            e->beginBlock(m, t);
            e->render(&L[base + (size_t)i], &R[base + (size_t)i], m);
            if (t.playing) t.ppq += (double)m * t.bpm / (60.0 * FS);
            i += m;
        }
    }
    void go(int n) { go(n, [](int) {}); }
    static float rms(const Sig& x, int from, int to)
    {
        double s = 0;
        from = std::max(0, from); to = std::min((int)x.size(), to);
        for (int i = from; i < to; ++i) s += (double)x[(size_t)i] * x[(size_t)i];
        return (float)std::sqrt(s / std::max(1, to - from));
    }
    float peak() const { float p = 0; for (size_t i = 0; i < L.size(); ++i) p = std::max(p, std::max(std::fabs(L[i]), std::fabs(R[i]))); return p; }
    bool finite(float lim = 1.0001f) const
    {
        for (size_t i = 0; i < L.size(); ++i)
            if (!std::isfinite(L[i]) || !std::isfinite(R[i]) || std::fabs(L[i]) > lim || std::fabs(R[i]) > lim) return false;
        return true;
    }
};

static float db(float a) { return 20.0f * std::log10(std::max(a, 1e-9f)); }
static int sec(float s) { return (int)(s * FS); }

// Power at one frequency (Goertzel), over [from, to).
static double tone(const Sig& x, int from, int to, double hz)
{
    const double w = 2.0 * 3.141592653589793 * hz / FS, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (int i = from; i < to; ++i)
    {
        const double hann = 0.5 - 0.5 * std::cos(2.0 * 3.141592653589793 * (i - from) / (to - from));
        const double s0 = x[(size_t)i] * hann + c * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}

static uint16_t absMask(int root, int type) { const uint16_t m = kTypeMask[type]; return (uint16_t)(((m << root) | (m >> (12 - root))) & 0xFFF); }

int main()
{
    // ---- Bend off is bit-identical ------------------------------------------------------------------------------------
    {
        auto play = [](const std::vector<float>& v, int bpl) {
            Run r(v);
            r.go(sec(6.0f), [&](int at) {
                if (at == 0) r.e->noteOn(48, 100);
                if (at == sec(1.5f) / 256 * 256) { r.e->noteOff(48); r.e->noteOn(57, 90); }
                if (at == sec(3.0f) / 256 * 256) r.e->panelChord(26, true);
                r.e->setPlate((float)((at / 256) % 40) / 39.0f, false);
                if (at == sec(4.0f) / 256 * 256) r.e->wheel(0.9f);
            });
            (void)bpl;
            return r;
        };
        const auto base = values({});
        const auto bent = values({ { kBSag, 127 }, { kBStutter, 127 }, { kBRatchet, 127 }, { kBCross, 127 }, { kBCrush, 127 },
                                   { kBDrift, 127 }, { kBPlate, 2 } });
        Run a = play(base, 0), b = play(bent, 0);
        CHECK(a.L == b.L && a.R == b.R, "Bend off is not bit-identical");
        auto bentOn = bent;
        bentOn[kBend] = 1;
        Run c = play(bentOn, 0);
        CHECK(c.L != a.L, "Bend on changes nothing");
        CHECK(c.finite(), "Bend on (everything up) out of range");
        // each bend on its own changes the sound
        const int bends[] = { kBSag, kBStutter, kBRatchet, kBCross, kBCrush, kBDrift };
        for (int k : bends)
        {
            auto v = base;
            v[kBend] = 1;
            v[(size_t)k] = 110;
            Run d = play(v, 0);
            CHECK(d.L != a.L, "bend %s changes nothing", paramDef(k).name);
            CHECK(d.finite(), "bend %s out of range", paramDef(k).name);
        }
    }

    // ---- the plate: only chord tones, in range, for every chord key -----------------------------------------------------------
    {
        for (int span = 1; span <= 4; ++span)
            for (int oct = -2; oct <= 1; ++oct)
            {
                Run r(values({ { kSpan, (float)span }, { kOctave, (float)oct } }));
                for (int k = 1; k <= 36; ++k)
                {
                    r.e->panelChord(k, false);
                    static const int rt[3] = { kMaj, kMin, kDom7 };
                    const uint16_t m = absMask((k - 1) % 12, rt[(k - 1) / 12]);
                    const int lo = 48 + 12 * oct, hi = lo + 12 * span;
                    bool ok = r.e->plateCount() >= 2 * span + 1;
                    int prev = -1;
                    for (int i = 0; i < r.e->plateCount(); ++i)
                    {
                        const int nt = r.e->plateNote(i);
                        ok = ok && nt >= lo && nt <= hi && (m & (1u << (nt % 12))) && nt > prev;
                        prev = nt;
                    }
                    // every chord tone in range is on the plate
                    int want = 0;
                    for (int nt = lo; nt <= hi; ++nt) want += (m >> (nt % 12)) & 1;
                    ok = ok && want == r.e->plateCount();
                    CHECK(ok, "span %d octave %d chord key %d: plate holds a wrong note", span, oct, k);
                }
            }
    }

    // ---- a stroke plucks each string it crosses once; a plucked string rings at its own pitch -----------------------------
    {
        Run r(values({ { kRhythm, 0 }, { kBass, 0 }, { kAuto, 0 }, { kPadStrum, 0 }, { kChordVol, 0 } }));
        r.e->panelChord(1, false);   // C
        const int n = r.e->plateCount();
        r.go(256);
        const uint32_t p0 = r.e->plucks();
        // a slow stroke bottom to top over ~0.5 s
        r.go(sec(0.6f), [&](int at) { r.e->setPlate(std::min(1.0f, (float)(at - 256) / (float)sec(0.5f)), false); });
        CHECK(r.e->plucks() - p0 == (uint32_t)(n - 1), "a full stroke plucked %u strings, wants %d", r.e->plucks() - p0, n - 1);
        // and back down in one 256-sample block (a fast flick) - still every string, no jump
        const uint32_t p1 = r.e->plucks();
        r.e->setPlate(0.0f, false);
        r.go(256);
        CHECK(r.e->plucks() - p1 == 1u, "a far jump should pluck only the string it lands on (%u plucks)", r.e->plucks() - p1);
        // a medium flick across 6 strings inside one block
        r.e->setPlate(5.5f / (float)n, false);
        const uint32_t p2 = r.e->plucks();
        r.go(256);
        CHECK(r.e->plucks() - p2 == 5u, "a 6-string flick plucked %u", r.e->plucks() - p2);

        // lifted at the top, finger comes back at the bottom and sweeps up: every string, the bottom one included
        r.e->setPlate(1.0f, false);
        r.go(sec(0.2f));
        const uint32_t p3 = r.e->plucks();
        const int t3 = (int)r.L.size();
        r.go(sec(0.6f), [&](int at) { r.e->setPlate(std::min(1.0f, (float)(at - t3) / (float)sec(0.5f)), false); });
        CHECK(r.e->plucks() - p3 == (uint32_t)n, "re-entry from the bottom plucked %u strings, wants %d", r.e->plucks() - p3, n);
        // after a rest, a touch a few strings away sounds only that string
        r.e->setPlate(1.5f / (float)n, true);
        r.go(sec(0.2f));
        const uint32_t p4 = r.e->plucks();
        r.e->setPlate(5.5f / (float)n, false);
        r.go(256);
        CHECK(r.e->plucks() - p4 == 1u, "a new touch 4 strings away plucked %u", r.e->plucks() - p4);

        // pitch: pluck the 5th string alone and look for its note against the notes a semitone away
        for (int hv = 0; hv < 6; ++hv)
        {
            Run q(values({ { kRhythm, 0 }, { kBass, 0 }, { kAuto, 0 }, { kPadStrum, 0 }, { kChordVol, 0 }, { kHarpVoice, (float)hv } }));
            q.e->panelChord(10, false);   // A
            q.e->setPlate(3.5f / (float)q.e->plateCount(), true);
            q.go(512);
            q.e->setPlate(4.5f / (float)q.e->plateCount(), false);
            q.go(sec(0.8f));
            const float hz = midiHz((float)q.e->plateNote(4));
            const int a = 512 + sec(0.05f), b = 512 + sec(0.45f);
            Sig mono(q.L.size());
            for (size_t i = 0; i < mono.size(); ++i) mono[i] = q.L[i] + q.R[i];
            const double on = tone(mono, a, b, hz), lo = tone(mono, a, b, hz / 1.0595), hi = tone(mono, a, b, hz * 1.0595);
            const float d = (float)(10.0 * std::log10(on / std::max(lo, hi)));
            CHECK(d > 20.0f, "harp voice %s: string not at its pitch (%.1f dB over a semitone away)", kChHarpVoice[hv], d);
        }
    }

    // ---- key modes --------------------------------------------------------------------------------------------------------
    {
        struct Case { std::vector<int> notes; int keys, type, root, want; };
        const Case cases[] = {
            { { 36 }, 0, 0, 0, kMaj }, { { 48 + 9 }, 0, 0, 9, kMin }, { { 60 + 7 }, 0, 0, 7, kDom7 },
            { { 36 + 2, 60 + 2 }, 0, 0, 2, kMaj7 }, { { 48 + 4, 60 + 4 }, 0, 0, 4, kMin7 },
            { { 36 + 5, 48 + 5 }, 0, 0, 5, kDim }, { { 36 + 11, 48 + 11, 60 + 11 }, 0, 0, 11, kAug },
            { { 72 + 3 }, 0, 0, 3, kMaj },     // the rows repeat every three octaves
            { { 24 + 6 }, 0, 0, 6, kDom7 },    // and below: 24..35 is the seventh row
            { { 50 }, 1, kSus4, 2, kSus4 }, { { 61 }, 1, kMin7b5, 1, kMin7b5 },
            { { 60, 64, 67, 71 }, 2, 0, 0, kMaj7 }, { { 57, 60, 64 }, 2, 0, 9, kMin },
        };
        for (const Case& c : cases)
        {
            Run r(values({ { kKeys, (float)c.keys }, { kType, (float)c.type } }));
            for (int nt : c.notes) r.e->noteOn(nt, 100);
            const bool ok = r.e->effectiveRoot() == c.root && r.e->effectiveMask() == kTypeMask[c.want];
            CHECK(ok, "keys %d notes %d..: root %d mask %03x, wants root %d %s", c.keys, c.notes[0], r.e->effectiveRoot(),
                  r.e->effectiveMask(), c.root, kChType[c.want]);
        }
        // the newest key decides the root
        Run r(values({}));
        r.e->noteOn(36, 100); r.e->noteOn(36 + 7, 100);
        CHECK(r.e->effectiveRoot() == 7, "newest key does not win");
        r.e->noteOff(36 + 7);
        CHECK(r.e->effectiveRoot() == 0 && r.e->chordActive(), "releasing the newest key does not fall back");
    }

    // ---- Hold, release, the OFF key ------------------------------------------------------------------------------------------
    {
        Run r(values({ { kHold, 0 } }));
        r.e->noteOn(36, 100); r.go(sec(0.5f));
        CHECK(r.e->activeChordVoices() == 3, "a major chord sounds %d chord voices", r.e->activeChordVoices());
        r.e->noteOff(36); r.go(sec(0.05f));
        CHECK(r.e->activeChordVoices() == 0 && !r.e->chordActive(), "the chord keeps sounding without Hold");
        Run h(values({ { kHold, 1 } }));
        h.e->noteOn(36, 100); h.go(sec(0.5f)); h.e->noteOff(36); h.go(sec(1.0f));
        CHECK(h.e->activeChordVoices() == 3 && h.e->chordActive() && h.e->running(), "Hold does not hold");
        h.e->panelChord(0, false); h.go(256);
        CHECK(h.e->activeChordVoices() == 0 && !h.e->running(), "the OFF key does not stop everything");
        const uint32_t k0 = h.e->drumHits(kKick) + h.e->drumHits(kHat);
        h.go(sec(2.0f));
        CHECK(h.e->drumHits(kKick) + h.e->drumHits(kHat) == k0, "drums play after OFF");
        // Held keys + Hold: the chord you played stays, the next one replaces it
        Run k(values({ { kKeys, 2 }, { kHold, 1 } }));
        k.e->noteOn(60, 100); k.e->noteOn(64, 100); k.e->noteOn(67, 100);
        k.e->noteOff(60); k.e->noteOff(64); k.e->noteOff(67);
        CHECK(k.e->effectiveMask() == kTypeMask[kMaj] && k.e->effectiveRoot() == 0, "Held + Hold loses the chord");
        k.e->noteOn(62, 100); k.e->noteOn(65, 100); k.e->noteOn(69, 100);
        CHECK(k.e->effectiveMask() == kTypeMask[kMin] && k.e->effectiveRoot() == 2, "Held + Hold does not take the next chord");
    }

    // ---- common tones stay put -----------------------------------------------------------------------------------------------
    {
        Run r(values({ { kAttack, 60 } }));
        r.e->panelChord(1, false); r.go(sec(1.0f));            // C E G
        const float before = Run::rms(r.L, sec(0.8f), sec(1.0f));
        r.e->panelChord(22, false); r.go(sec(0.03f));           // Am: A C E, C and E keep sounding
        CHECK(r.e->activeChordVoices() == 3, "Am after C: %d voices", r.e->activeChordVoices());
        const float after = Run::rms(r.L, sec(1.0f), sec(1.03f));
        CHECK(after > 0.3f * before, "common tones restarted (level %.1f dB)", db(after / before));
    }

    // ---- tempo: free clock, and locked to the MPC ---------------------------------------------------------------------------
    {
        auto hitsPerBar = [](int pat, int d) {
            const Pattern& p = pattern(pat);
            if (!p.drum[d]) return 0;
            int c = 0;
            for (int i = 0; i < p.spb * p.beats; ++i) c += p.drum[d][i] != '.';
            return c;
        };
        const int pats[] = { 0, 2, 5, 6, 9 };
        for (int pat : pats)
            for (int bpm : { 90, 120 })
            {
                Run r(values({ { kClock, 1 }, { kTempo, (float)bpm }, { kPattern, (float)pat }, { kHold, 1 } }));
                const Pattern& p = pattern(pat);
                const double barSec = 60.0 / bpm * p.beats;
                r.e->noteOn(36, 100);
                r.go((int)(barSec * 4.0 * FS) - 64);
                const int d = hitsPerBar(pat, kKick) ? kKick : kHat;
                CHECK((int)r.e->drumHits(d) == 4 * hitsPerBar(pat, d), "%s at %d BPM: %u hits in 4 bars, wants %d",
                      kChPattern[pat], bpm, r.e->drumHits(d), 4 * hitsPerBar(pat, d));
            }
        // locked to the MPC: 100 BPM, starting mid-song; the hits fall on the MPC's grid
        Run r(values({ { kClock, 0 }, { kTempo, 60 }, { kHold, 1 } }));
        r.t.playing = true; r.t.ppqValid = true; r.t.tempoValid = true; r.t.bpm = 100.0; r.t.ppq = 7.0; r.t.barStartPpq = 4.0;
        r.e->noteOn(36, 100);
        // render 8 beats: from beat 7 to beat 15
        r.go((int)(8.0 * 60.0 / 100.0 * FS));
        const int perBar = hitsPerBar(0, kHat);
        CHECK((int)r.e->drumHits(kHat) == 2 * perBar, "locked: %u hats in two bars, wants %d", r.e->drumHits(kHat), 2 * perBar);
        // the first kick lands on beat 8 (a bar line), within one block
        Run s(values({ { kClock, 0 }, { kHold, 1 }, { kHarpVol, 0 }, { kChordVol, 0 }, { kBassVol, 0 } }));
        s.t.playing = true; s.t.ppqValid = true; s.t.tempoValid = true; s.t.bpm = 100.0; s.t.ppq = 6.5; s.t.barStartPpq = 4.0;
        s.block = 32;
        s.e->noteOn(36, 100);
        int first = -1;
        for (int i = 0; i < sec(1.2f) / 32 && first < 0; ++i) { s.go(32); if (s.e->drumHits(kKick) > 0) first = (int)s.L.size(); }
        // joining at beat 6.5 of a bar that started on beat 4: step 10 of the bar; the first kick is the pattern's next
        int step = 10;
        while (step < 16 && pattern(0).drum[kKick][step] == '.') ++step;
        const int want = (int)((double)(step - 10) * 0.25 * 60.0 / 100.0 * FS);
        CHECK(first >= want && first <= want + 48, "locked: the first kick at sample %d, wants about %d", first, want);
        // Sync: no chord, no rhythm; let go and the bar finishes, then it stops
        Run y(values({ { kClock, 1 }, { kTempo, 120 } }));
        y.go(sec(2.0f));
        CHECK(y.e->drumHits(kKick) + y.e->drumHits(kHat) == 0u, "Sync plays with no chord");
        y.e->noteOn(36, 100); y.go(sec(0.6f)); y.e->noteOff(36); y.go(sec(1.6f));
        CHECK(y.e->running() == false && y.e->drumHits(kHat) == (uint32_t)hitsPerBar(0, kHat), "Sync does not finish the bar and stop (%u hats)", y.e->drumHits(kHat));
        // Run plays with no chord
        Run u(values({ { kClock, 1 }, { kRhythm, 2 } }));
        u.go(sec(2.0f));
        CHECK(u.e->drumHits(kHat) > 4, "Run does not run");
    }

    // ---- auto bass and the walk ----------------------------------------------------------------------------------------------
    {
        Run r(values({ { kClock, 1 }, { kTempo, 120 }, { kHold, 1 } }));
        r.e->panelChord(1 + 12 + 4, false);   // Em
        bool ok = true;
        for (int i = 0; i < 40; ++i)
        {
            r.go(sec(0.1f));
            const int nt = r.e->lastBassNote();
            if (nt >= 0) ok = ok && (absMask(4, kMin) & (1u << (nt % 12))) && nt >= 28 && nt < 52;
        }
        CHECK(ok && r.e->bassNotes() > 4, "Vamp bass plays a note outside the chord (%u notes)", r.e->bassNotes());
        // the walk: R 3 5 and a half step under the next bar's root
        Run w(values({ { kClock, 1 }, { kTempo, 120 }, { kHold, 1 }, { kBass, 2 }, { kProg, 1 } }));
        w.e->panelChord(1, false);    // C, then G (I-V-vi-IV)
        std::vector<int> seq;
        int last = -2;
        for (int i = 0; i < sec(2.0f) / 64; ++i)
        {
            w.go(64);
            if ((int)w.e->bassNotes() != last) { last = (int)w.e->bassNotes(); seq.push_back(w.e->lastBassNote()); }
        }
        // bar 1 over C: C E G then F# (under G)
        const bool walk = seq.size() >= 4 && seq[0] % 12 == 0 && seq[1] % 12 == 4 && seq[2] % 12 == 7 && seq[3] % 12 == 6;
        CHECK(walk, "the walk is not R 3 5 and a lead into the next root");
    }

    // ---- chord memory: one chord a bar -------------------------------------------------------------------------------------
    {
        Run r(values({ { kClock, 1 }, { kTempo, 120 }, { kHold, 1 }, { kProg, 1 } }));
        r.e->panelChord(8, false);   // G: G D Em C
        const int want[4] = { 7, 2, 4, 0 };
        bool ok = true;
        for (int bar = 0; bar < 8; ++bar)
        {
            r.go(sec(1.0f));   // 2 s a bar at 120: look in the middle of each bar
            const int root = r.e->effectiveRoot();
            r.go(sec(1.0f));
            ok = ok && root == want[bar % 4];
        }
        CHECK(ok, "I-V-vi-IV from G does not play G D Em C");
        CHECK(r.e->effectiveMask() == kTypeMask[kMaj], "the progression's IV is not major");
    }

    // ---- auto strum keeps its note value ----------------------------------------------------------------------------------
    {
        const int per[5] = { 1, 2, 3, 4, 6 };
        for (int rate = 0; rate < 5; ++rate)
        {
            Run r(values({ { kClock, 1 }, { kTempo, 120 }, { kHold, 1 }, { kAuto, 1 }, { kRate, (float)rate }, { kPadStrum, 0 } }));
            r.e->panelChord(1, false);
            r.go(sec(4.0f) - 64);   // 8 beats
            CHECK((int)r.e->plucks() == 8 * per[rate], "auto strum %s: %u plucks in 8 beats, wants %d", kChRate[rate],
                  r.e->plucks(), 8 * per[rate]);
        }
    }

    // ---- a load moves the plate silently -----------------------------------------------------------------------------------
    {
        Run r(values({ { kAuto, 0 }, { kPadStrum, 0 }, { kRhythm, 0 } }));
        r.e->panelChord(1, false);
        r.e->setPlate(0.9f, true);
        r.go(512);
        CHECK(r.e->plucks() == 0u, "a silent plate move plucked");
    }

    // ---- block size does not change the sound ------------------------------------------------------------------------------
    {
        auto play = [](int block) {
            Run r(values({}));
            r.block = block;
            r.go(sec(5.0f), [&](int at) {
                if (at == 0) r.e->noteOn(41, 100);
                if (at == 512 * 100) { r.e->noteOff(41); r.e->noteOn(45, 100); }
            });
            return r;
        };
        Run a = play(32), b = play(512);
        CHECK(a.L == b.L && a.R == b.R, "block size 32 and 512 differ");
    }

    // ---- the default program moves on its own --------------------------------------------------------------------------------
    {
        Run r(programValues(programs()[0]));
        r.e->noteOn(36, 100);
        r.go(sec(1.0f));
        const uint32_t p1 = r.e->plucks(), d1 = r.e->drumHits(kHat);
        r.go(sec(3.0f));
        CHECK(r.e->plucks() >= p1 + 8 && r.e->drumHits(kHat) >= d1 + 8, "the default program does not move by itself");
        CHECK(std::string(programs()[0].name) == "Front Porch", "program 0 is not Front Porch");
    }

    // ---- every program: finite, under full scale, not silent, balanced ------------------------------------------------------
    {
        int bent = 0;
        for (const ProgDef& p : programs())
        {
            bent += std::strncmp(p.name, "Bent: ", 6) == 0;
            Run r(programValues(p));
            r.go(sec(10.0f), [&](int at) {
                const int k = at / sec(2.0f);
                static const int roots[5] = { 36, 43, 48 + 9, 41, 60 + 7 };
                if (at % sec(2.0f) < 256)
                {
                    if (k > 0) r.e->noteOff(roots[(k - 1) % 5]);
                    r.e->noteOn(roots[k % 5], 100);
                }
                // a stroke up and down the plate each second
                const float ph = (float)(at % sec(1.0f)) / (float)sec(1.0f);
                r.e->setPlate(ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f, false);
            });
            const float l = Run::rms(r.L, 0, (int)r.L.size()), rr = Run::rms(r.R, 0, (int)r.R.size());
            CHECK(r.finite(), "program %s not finite / over full scale", p.name);
            CHECK(r.peak() < 0.95f, "program %s peak %.2f", p.name, r.peak());
            CHECK(db(std::max(l, rr)) > -36.0f, "program %s is too quiet (%.1f dB)", p.name, db(std::max(l, rr)));
            CHECK(std::fabs(db(l / rr)) < 1.5f, "program %s left / right off by %.1f dB", p.name, db(l / rr));
            std::printf("  %-22s rms %5.1f dB  peak %5.1f dB  L-R %+.1f dB\n", p.name, db(std::sqrt(0.5f * (l * l + rr * rr))),
                        db(r.peak()), db(l / rr));
        }
        const int n = (int)programs().size();
        CHECK(n >= 8 + 3 && n <= 24 + 6 && bent >= 3 && bent <= 6, "program count %d (%d Bent)", n, bent);
        // every program's values are in range
        for (const ProgDef& p : programs())
            for (const KV& x : p.kv)
                CHECK(x.v >= paramDef(x.p).lo && x.v <= paramDef(x.p).hi, "program %s: %s out of range", p.name, paramDef(x.p).name);
    }

    // ---- sample rates -----------------------------------------------------------------------------------------------------
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        const float keep = FS;
        FS = fs;
        Run r(values({ { kClock, 1 }, { kTempo, 120 }, { kHold, 1 } }), fs);
        r.e->noteOn(36, 100);
        r.go((int)(8.0f * fs) - 64);
        CHECK(r.finite(), "%.0f Hz: out of range", fs);
        CHECK(r.e->drumHits(kHat) == 4u * 8u, "%.0f Hz: %u hats in 4 bars", fs, r.e->drumHits(kHat));
        FS = keep;
    }

    // ---- fuzz: 30 s of everything at random -----------------------------------------------------------------------------------
    {
        Rng g;
        g.s = 12345;
        Run r(values({}));
        bool ok = true;
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = defaultValue(i);
        long total = 0;
        while (total < (long)sec(30.0f))
        {
            const int m = 1 + (int)(g.uni() * 511.0f);
            if (g.uni() < 0.05f)
            {
                const int p = (int)(g.uni() * kNumParams) % kNumParams;
                const ParamDef& d = paramDef(p);
                v[p] = d.kind == Kind::Float ? d.lo + g.uni() * (d.hi - d.lo) : (float)(int)(d.lo + g.uni() * (d.hi - d.lo + 0.99f));
                r.e->set(toSettings(v));
            }
            const float x = g.uni();
            if (x < 0.06f) r.e->noteOn((int)(g.uni() * 128.0f) & 127, 1 + (int)(g.uni() * 126.0f));
            else if (x < 0.11f) r.e->noteOff((int)(g.uni() * 128.0f) & 127);
            else if (x < 0.13f) r.e->panelChord((int)(g.uni() * 37.0f), g.uni() < 0.5f);
            else if (x < 0.14f) r.e->allNotesOff();
            else if (x < 0.20f) r.e->wheel(g.uni());
            if (g.uni() < 0.3f) r.e->setPlate(g.uni(), g.uni() < 0.1f);
            if (g.uni() < 0.01f) { r.t.playing = !r.t.playing; r.t.ppqValid = true; r.t.tempoValid = g.uni() < 0.8f; r.t.bpm = 40 + g.uni() * 200; }
            if (g.uni() < 0.002f) r.e->reset();
            Sig L((size_t)m), R((size_t)m);
            r.e->beginBlock(m, r.t);
            r.e->render(L.data(), R.data(), m);
            if (r.t.playing) r.t.ppq += m * r.t.bpm / (60.0 * FS);
            for (int i = 0; i < m; ++i) ok = ok && std::isfinite(L[(size_t)i]) && std::isfinite(R[(size_t)i]) && std::fabs(L[(size_t)i]) <= 1.0001f && std::fabs(R[(size_t)i]) <= 1.0001f;
            total += m;
        }
        CHECK(ok, "fuzz: non-finite or over full scale");
    }

    // ---- CPU ---------------------------------------------------------------------------------------------------------------
    {
        Run r(values({ { kRate, 4 }, { kSustain, 127 }, { kAuto, 3 }, { kClock, 1 } }));
        r.e->noteOn(36, 100);
        const auto t0 = std::chrono::steady_clock::now();
        r.go(sec(20.0f), [&](int at) { r.e->setPlate((float)((at / 256) % 64) / 63.0f, false); });
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("CPU: %.2f %% of one core of this machine (busiest case: every string ringing, fast strums, 44.1 kHz)\n", 100.0 * s / 20.0);
    }

    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
