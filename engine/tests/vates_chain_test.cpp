// Quids Axonanon into Vates IV: both engines in a chain, as in two MIDI FX slots of one track. Vates IV's engine here is an exact
// copy of version 0.2.1 (particledots/VatesIV, commit 95ca13c), never edited.
// Its settings are the ones the README gives: slot 7 "Bank: modes", every channel in MIDI mode "Notes + quantize", no interaction.

#include "quids/Engine.h"
#include "quids/Presets.h"
#include "quids/Scales.h"
#include "vates/Edit.h"
#include "vates/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <vector>

static long long checks = 0, failures = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { if (++failures <= 30) { std::printf ("FAIL line %d: %s   ", __LINE__, #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

struct Msg { int offset, status, d1, d2; };

struct FirstSink final : quids::Sink
{
    std::vector<Msg> out;
    void note (int o, int ch, int n, int v) override { out.push_back ({ o, (v > 0 ? 0x90 : 0x80) | (ch - 1), n, v }); }
    void cc (int o, int ch, int n, int v) override   { out.push_back ({ o, 0xB0 | (ch - 1), n, v }); }
    void pass (int) override {}
};
struct SecondSink final : vates::Sink
{
    std::vector<Msg> out;
    int passed = 0;
    void send (int o, int st, int d1, int d2) override { out.push_back ({ o, st, d1, d2 }); }
    void pass (int) override { ++passed; }
};

struct Chain
{
    quids::Engine a;
    vates::Engine b;
    quids::Settings s;
    vates::State state = vates::defaultState();
    vates::Settings vs;
    double ppq = 0.0, bpm = 120.0, loopStart = 0.0, loopEnd = 4.0;
    bool playing = true, looping = false;
    long long now = 0;
    int in[4] = { -1, -1, -1, -1 }, struck[4] = {}, played[4] = {}, wrongNote = 0, wrongPlace = 0, passed = 0;
    std::map<int, int> on;                                       // what the instrument has on

    explicit Chain (int harmony = 0)
    {
        a.prepare (48000.0); b.prepare (48000.0);
        state.work = vates::factorySlot (6);
        for (auto& m : state.work.midiMode) m = vates::kMidiNotesQuantize;
        b.setProgram (state.work, state.routing);
        vs.harmony = harmony;
        s.scale = 27;                                            // Chromatic: Vates IV does the quantizing
    }
    void block (int n)
    {
        quids::Block qb; qb.playing = playing; qb.havePosition = true; qb.ppq = ppq; qb.bpm = bpm; qb.numSamples = n; qb.looping = looping; qb.loopStart = loopStart; qb.loopEnd = loopEnd;
        FirstSink one; a.process (s, qb, nullptr, 0, one);
        std::stable_sort (one.out.begin(), one.out.end(), [] (const Msg& x, const Msg& y) { return x.offset < y.offset; });
        std::vector<vates::InEvent> ev;
        for (auto& m : one.out)
        {
            ev.push_back ({ m.offset, (uint8_t) m.status, (uint8_t) m.d1, (uint8_t) m.d2, true });
            if ((m.status & 0xF0) == 0x90) { in[m.status & 3] = m.d1; ++struck[m.status & 3]; }
        }
        vates::Transport t; t.playing = playing; t.havePpq = true; t.ppq = ppq; t.bpm = bpm; t.looping = looping; t.loopStart = loopStart; t.loopEnd = loopEnd;
        SecondSink two; b.process (vs, t, ev.data(), (int) ev.size(), n, false, two);
        passed += two.passed;
        for (auto& m : two.out)
        {
            const int ch = m.status & 15, key = ch * 128 + m.d1;
            if ((m.status & 0xF0) == 0x90 && m.d2 > 0)
            {
                on[key] = 1;
                if (ch > 3) { ++wrongPlace; continue; }
                ++played[ch];
                // the note is its own channel's note, on the nearest note of the slot's scale (a tie goes down)
                const unsigned mask = vates::heardMask (state.work.cell[ch][vs.harmony]);
                int want = -1;
                for (int away = 0; away < 12 && want < 0; ++away) for (int c : { in[ch] - away, in[ch] + away }) if (want < 0 && c >= 0 && ((mask >> (c % 12)) & 1u)) want = c;
                if (one.out.size() < 8) wrongNote += m.d1 != want;                    // one strike a channel in this block
            }
            else if ((m.status & 0xF0) == 0x80 || (m.status & 0xF0) == 0x90) on[key] = 0;
        }
        now += n;
        if (playing) { ppq += n * bpm / 60.0 / 48000.0; if (looping && ppq >= loopEnd - 1.0e-9) ppq = loopStart + (ppq - loopEnd); }
    }
    int left() const { int n = 0; for (auto& k : on) n += k.second; return n; }
};

int main()
{
    int total = 0, given = 0;
    for (int preset = 0; preset < quids::presets::kNum; ++preset) for (int harmony : { 0, 1, 5 })
    {
        Chain c (harmony);
        c.s = quids::presets::apply (preset, c.s);
        if (preset == 0) CHECK (c.s.scale == 27, "a preset leaves the scale alone");
        while (c.ppq < 64.0) c.block (256);
        for (int i = 0; i < 4; ++i)
        {
            given += c.struck[i]; total += c.played[i];
            CHECK (! c.s.on[i] ? c.played[i] == 0 : (c.played[i] >= 6 && c.played[i] <= c.struck[i]), "%s, harmony %d: channel %d gives Vates IV %d notes and it plays %d", quids::presets::kNames[preset], harmony + 1, i + 1, c.struck[i], c.played[i]);
        }
        CHECK (c.wrongNote == 0 && c.wrongPlace == 0 && c.passed == 0, "%s: every note quantized on its own channel, none slips past (%d, %d, %d)", quids::presets::kNames[preset], c.wrongNote, c.wrongPlace, c.passed);
        c.playing = false; c.block (256);
        CHECK (c.left() == 0, "%s: Stop leaves nothing on", quids::presets::kNames[preset]);
    }
    std::mt19937 g (5);
    int stuck = 0;
    for (int round = 0; round < 120; ++round)
    {
        Chain c ((int) (g() % 8));
        c.s = quids::presets::apply ((int) (g() % quids::presets::kNum), c.s);
        for (int i = 0; i < 400; ++i)
        {
            if (g() % 40 == 0) c.playing = ! c.playing;
            if (g() % 40 == 0) c.ppq = (double) (g() % 64000) / 1000.0;
            if (g() % 50 == 0) { c.looping = ! c.looping; c.loopStart = std::floor (c.ppq); c.loopEnd = c.loopStart + 1.0 + (double) (g() % 3); }
            if (g() % 30 == 0) c.s = quids::presets::apply ((int) (g() % quids::presets::kNum), c.s);
            if (g() % 60 == 0) c.vs.harmony = (int) (g() % 8);
            c.block (1 + (int) (g() % 1024));
        }
        c.playing = false; c.block (256); stuck += c.left();
    }
    CHECK (stuck == 0, "stops, jumps, cycles, presets and harmonies in both: %d notes left on", stuck);
    std::printf ("into Vates IV: %d presets at 3 harmonies, %d notes in, %d out; 120 rough sessions, %d left on\n", quids::presets::kNum, given, total, stuck);
    if (failures == 0) std::printf ("chain tests: %lld checks passed\n", checks); else std::printf ("chain tests: %lld of %lld checks FAILED\n", failures, checks);
    return failures == 0 ? 0 : 1;
}
