// Strumz.cpp - Strumz: a strum-plate chord instrument for standalone MPCs. Pick a chord (the screen's chord keys, or
// pads / a MIDI keyboard), run a finger or a Q-Link along the strum plate, and a harp-like run plays across that chord,
// always in tune. Underneath: a soft chord voice, a small rhythm box with an auto bass, auto strum and chord memory,
// plus a BENT page of bends.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/strumz_engine.h, the parameter list in src/strumz_params.h and the programs in
// src/strumz_programs.h (all shared with the tests). This file turns parameters, MIDI and the MPC's clock into engine
// calls.
//
// Threads: Strumz never calls the host (bar the preset report after a program pick, gc_preset_report.h), never writes
// its own parameters and starts no threads. prepare()/reset() can arrive on the UI thread while process() runs (host
// contract), so they only raise a flag and the engine is reset at the start of the next block, on the audio thread.
//
// The chord keys on the screen are a parameter (Chord). A new value is a key press. A program pick or a project load
// writes many parameters at once; when three or more change in one block, Strumz takes it as a load and starts no
// sound: the plate and the keys just move to where they now are.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "strumz_engine.h"
#include "strumz_params.h"
#include "strumz_programs.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace smz;

class Strumz : public mpc::Plugin
{
public:
    Strumz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        for (int i = 0; i < kNumParams; ++i)
        {
            const ParamDef& d = paramDef(i);
            switch (d.kind)
            {
                case Kind::Float: addParam(floatParam(d.id, d.name, d.lo, d.hi, d.def, "", 0)); break;
                case Kind::Int: addParam(intParam(d.id, d.name, (int)d.lo, (int)d.hi, (int)d.def)); break;
                case Kind::Bool: addParam(boolParam(d.id, d.name, d.def > 0.5f)); break;
                case Kind::Choice:
                {
                    std::vector<std::string> c;
                    for (int k = 0; k < d.numChoices; ++k) c.emplace_back(d.choices[k]);
                    addParam(choiceParam(d.id, d.name, std::move(c), (int)d.def));
                    break;
                }
            }
        }
        if (numParams() != kNumParams) mpc::log("Strumz: parameter count mismatch");
        for (const ProgDef& p : programs()) addProgram(p.name, programValues(p));
        engine_.prepare(48000.0f);   // ready even if a host skipped prepare(); redone on the audio thread
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { fs_ = newFs; engine_.prepare((float)fs_); resetPending_.store(true); }
        bool load = false;
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) { engine_.reset(); load = true; }

        const int n = ctx.numFrames;
        if (ctx.numOutputs < 1 || !ctx.outputs || !ctx.outputs[0] || n <= 0) return;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] : nullptr;

        // parameters: a load (many at once) moves things silently; a single change of Chord is a key press
        float v[kNumParams];
        int changed = 0;
        for (int i = 0; i < kNumParams; ++i)
        {
            v[i] = get(i);
            if (i != kStrum && i != kStrumX && v[i] != last_[i]) ++changed;
        }
        if (first_ || changed >= 3) load = true;
        engine_.set(toSettings(v));
        const int chord = std::clamp((int)std::lround(v[kChord]), 0, 36);
        if (load)
        {
            // a load never starts a chord, but a load that sets the keys to Off stops one
            if (chord == 0 && !first_) engine_.panelChord(0, false);
        }
        else if (chord != (int)std::lround(last_[kChord]))
            engine_.panelChord(chord, true);
        engine_.setPlate(n127(v[kStrum]), load);
        for (int i = 0; i < kNumParams; ++i) last_[i] = v[i];
        first_ = false;

        TransportIn t;
        if (ctx.transport.valid)
        {
            t.playing = ctx.transport.playing;
            t.ppqValid = ctx.transport.ppqValid;
            t.tempoValid = ctx.transport.tempoValid;
            t.bpm = ctx.transport.bpm;
            t.ppq = ctx.transport.ppqPos;
            t.barStartPpq = ctx.transport.barStartPpq;
        }
        engine_.beginBlock(n, t);

        // render between MIDI events, so each lands on its own sample
        int pos = 0;
        for (int e = 0; e <= ctx.numMidiEvents; ++e)
        {
            const int at = e < ctx.numMidiEvents ? std::clamp(ctx.midi[e].sampleOffset, 0, n) : n;
            if (at > pos) { renderSpan(outL, outR, pos, at - pos); pos = at; }
            if (e < ctx.numMidiEvents) midi(ctx.midi[e]);
        }
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[48];
        const int iv = (int)std::lround(v);
        auto pct = [&](float x) { std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(n127(x) * 100.0f)); return std::string(buf); };
        auto db = [&](float g) {
            if (g <= 1e-6f) return std::string("Off");
            std::snprintf(buf, sizeof buf, "%+.1f dB", 20.0 * std::log10((double)g));
            return std::string(buf);
        };
        auto secs = [&](float s) {
            if (s < 1.0f) std::snprintf(buf, sizeof buf, "%d ms", (int)std::lround(s * 1000.0f));
            else std::snprintf(buf, sizeof buf, "%.1f s", (double)s);
            return std::string(buf);
        };
        switch (index)
        {
            case kLevel: case kHarpVol: case kChordVol: case kDrumVol: case kBassVol: out = db(volGain(v)); return true;
            case kSustain: out = secs(6.91f * sustainTau(v)); return true;    // time to fall 60 dB at middle C
            case kAttack: out = secs(attackTime(v)); return true;
            case kRelease: out = secs(releaseTime(v)); return true;
            case kRoll: out = secs(rollTime(v)); return true;
            case kTempo: std::snprintf(buf, sizeof buf, "%d BPM", iv); out = buf; return true;
            case kSpan: std::snprintf(buf, sizeof buf, iv == 1 ? "%d oct" : "%d octs", iv); out = buf; return true;
            case kOctave: std::snprintf(buf, sizeof buf, "%+d", iv); out = iv == 0 ? "0" : buf; return true;
            case kStrum: case kStrumX: case kHarpTone: case kChordTone: case kWidth: out = pct(v); return true;
            case kSwing: out = iv <= 0 ? "Off" : pct(v); return true;
            case kBSag: case kBStutter: case kBRatchet: case kBCross: case kBCrush: case kBDrift:
                out = iv <= 0 ? "Off" : pct(v); return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Strumz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('G', 'F', 'W', 'p');   // == "uid" in plugin.json
        i.version = 201;                                // 0.2.1
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = true;
        i.tailSamples = 8 * 48000;   // the longest Sustain rings for several seconds
        return i;
    }

    void renderSpan(float* outL, float* outR, int at, int len)
    {
        if (outR) { engine_.render(outL + at, outR + at, len); return; }
        // mono output: render a scratch right channel and keep the mid
        for (int done = 0; done < len;)
        {
            const int blk = std::min(kScratch, len - done);
            engine_.render(outL + at + done, scratch_, blk);
            for (int i = 0; i < blk; ++i) outL[at + done + i] = 0.5f * (outL[at + done + i] + scratch_[i]);
            done += blk;
        }
    }

    void midi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn()) engine_.noteOn(e.note(), e.velocity());
        else if (e.isNoteOff()) engine_.noteOff(e.note());
        else if (e.isAllNotesOff()) engine_.allNotesOff(e.controller() == 120);
        else if (e.isController() && e.controller() == 1) engine_.wheel((float)e.controllerValue() / 127.0f);
    }

    static constexpr int kScratch = 256;
    Engine engine_;
    double fs_ = 48000.0;
    float last_[kNumParams] = {};
    bool first_ = true;
    float scratch_[kScratch] = {};
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Strumz)
