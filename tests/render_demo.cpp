// Renders the demo (docs/demo/strumz-demo.wav, about 50 s, 44.1 kHz stereo) straight from the engine and the factory
// programs: no samples, nothing added after. tools/build_all.py turns it into an mp3 when ffmpeg is on the PATH.
//
//   1  Front Porch (the default)  C  G  Am  F    a hand stroke up the plate on every chord, the auto strum between
//   2  Dream Pop                  F  Am  G  C    celeste harp, string pad, slow ballad beat
//   3  Bossa Sunset               Am7 D7 Gmaj7 Cmaj7 from the pads in Root+Type mode, the plate rolled in quarters
//   4  Boom Bap Strum             Dm  Am  Bb  C  pad strums on the swung beat, then a downward hand stroke
//   5  Bent: Glass Rain           the bent plate (ninths) in random strums over a held E minor, then OFF
#include "strumz_engine.h"
#include "strumz_params.h"
#include "strumz_programs.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace smz;
static const float FS = 44100.0f;

static int progIndex(const char* name)
{
    const auto& ps = programs();
    for (size_t i = 0; i < ps.size(); ++i)
        if (std::strcmp(ps[i].name, name) == 0) return (int)i;
    std::fprintf(stderr, "no program %s\n", name);
    std::exit(1);
}

// panel chord index: major 1 + pc, minor 13 + pc, seventh 25 + pc (C = 0)
static int maj(int pc) { return 1 + pc; }
static int mnr(int pc) { return 13 + pc; }

struct Demo
{
    std::unique_ptr<Engine> e{ new Engine() };
    std::vector<float> L, R;
    TransportIn t;
    Demo() { e->prepare(FS); e->reset(); }
    void program(const char* name)
    {
        const auto v = programValues(programs()[(size_t)progIndex(name)]);
        e->set(toSettings(v.data()));
    }
    void render(float seconds)
    {
        const int n = (int)(seconds * FS);
        for (int i = 0; i < n;)
        {
            const int m = std::min(64, n - i);
            const size_t base = L.size();
            L.resize(base + (size_t)m); R.resize(base + (size_t)m);
            e->beginBlock(m, t);
            e->render(&L[base], &R[base], m);
            i += m;
        }
    }
    // a hand stroke across the plate from a to b over `seconds`, then the rest of `hold` seconds
    void stroke(float a, float b, float seconds, float hold)
    {
        e->setPlate(a, true);
        const int steps = std::max(1, (int)(seconds * FS / 64));
        for (int s = 1; s <= steps; ++s)
        {
            e->setPlate(a + (b - a) * (float)s / (float)steps, false);
            render(64.0f / FS);
        }
        render(std::max(0.0f, hold - seconds));
    }
};

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) { std::perror(path); std::exit(1); }
    const uint32_t n = (uint32_t)L.size(), bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)FS); u32((uint32_t)FS * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, L[i])) * 32767.0f);
        const int16_t b = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, R[i])) * 32767.0f);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

int main(int argc, char** argv)
{
    const char* out = argc > 1 ? argv[1] : "strumz-demo.wav";
    Demo d;

    // 1  Front Porch: 96 BPM, a bar is 2.5 s
    d.program("Front Porch");
    for (int pc : { 0, 7 })                    { d.e->panelChord(maj(pc), true); d.stroke(0.0f, 1.0f, 0.45f, 2.5f); }
    d.e->panelChord(mnr(9), true);             d.stroke(0.0f, 1.0f, 0.45f, 2.5f);
    d.e->panelChord(maj(5), true);             d.stroke(0.0f, 1.0f, 0.45f, 2.5f);
    d.e->panelChord(0, false);                 d.render(0.6f);

    // 2  Dream Pop: 84 BPM, a bar is about 2.86 s
    d.program("Dream Pop");
    for (int idx : { maj(5), mnr(9), maj(7), maj(0) }) { d.e->panelChord(idx, true); d.render(2.857f); }
    d.e->panelChord(0, false);                 d.render(0.8f);

    // 3  Bossa Sunset: Root+Type keys (Maj7 as the type); 128 BPM, a bar is 1.875 s, two bars a chord
    d.program("Bossa Sunset");
    {
        Settings s = toSettings(programValues(programs()[(size_t)progIndex("Bossa Sunset")]).data());
        const struct { int note, type; } seq[] = { { 57, 4 }, { 50, 2 }, { 55, 3 }, { 48, 3 } };   // Am7 D7 Gmaj7 Cmaj7
        for (const auto& c : seq)
        {
            s.type = c.type;
            d.e->set(s);
            d.e->noteOn(c.note, 100);
            d.render(3.75f);
            d.e->noteOff(c.note);
        }
    }
    d.e->panelChord(0, false);                 d.render(0.6f);

    // 4  Boom Bap Strum: 88 BPM, a bar is about 2.73 s; pads strum up, the last chord gets a hand stroke down
    d.program("Boom Bap Strum");
    for (int idx : { mnr(2), mnr(9), maj(10) }) { d.e->panelChord(idx, true); d.render(2.727f); }
    d.e->panelChord(maj(0), true);             d.stroke(1.0f, 0.0f, 0.35f, 2.727f);
    d.e->panelChord(0, false);                 d.render(0.6f);

    // 5  Bent: Glass Rain over E minor, then OFF and the tail
    d.program("Bent: Glass Rain");
    d.e->panelChord(mnr(4), true);             d.stroke(0.0f, 1.0f, 0.8f, 5.0f);
    d.e->panelChord(0, false);                 d.render(2.5f);

    float peak = 0;
    for (size_t i = 0; i < d.L.size(); ++i) peak = std::max(peak, std::max(std::fabs(d.L[i]), std::fabs(d.R[i])));
    writeWav(out, d.L, d.R);
    std::printf("demo: %.1f s, peak %.1f dBFS -> %s\n", (double)d.L.size() / FS, 20.0 * std::log10(std::max(1e-9f, peak)), out);
    return 0;
}
