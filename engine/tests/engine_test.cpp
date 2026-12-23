// The engine's own tests: no JUCE, no host. The build workflow runs them on every push, on Linux, on an Intel Mac and on an
// Apple Silicon Mac. The stand-in host is 8-Bit Cyfucked's.

#include "quids/Engine.h"
#include "quids/Presets.h"
#include "quids/Scales.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace quids;

static long long checks = 0, failures = 0;
#define CHECK(cond, ...)                                                                   \
    do {                                                                                   \
        ++checks;                                                                          \
        if (! (cond)) {                                                                    \
            if (++failures <= 40) { std::printf ("FAIL line %d: %s   ", __LINE__, #cond);  \
                                    std::printf (__VA_ARGS__); std::printf ("\n"); }       \
        }                                                                                  \
    } while (0)

// ------------------------------------------------------------------------------------------------ a stand-in host

struct Ev { long long at; char kind; int channel, number, value; };      // kind: n note, c CC, p passed message
static bool operator== (const Ev& a, const Ev& b) { return a.at == b.at && a.kind == b.kind && a.channel == b.channel && a.number == b.number && a.value == b.value; }

struct Recorder final : Sink
{
    std::vector<Ev> all;
    long long base = 0;
    int size = 0, lastOffset = 0, badOrder = 0, badOffset = 0;
    void look (int o) { badOffset += o < 0 || (size > 0 && o >= size) ? 1 : 0; }
    void note (int o, int ch, int n, int v) override { look (o); badOrder += o < lastOffset ? 1 : 0; lastOffset = o; all.push_back ({ base + o, 'n', ch, n, v }); }
    void cc (int o, int ch, int n, int v) override   { look (o); all.push_back ({ base + o, 'c', ch, n, v }); }
    void pass (int i) override                       { all.push_back ({ base + lastOffset, 'p', 0, i, 0 }); }
};

struct KeyAt { double q; bool on; int note; int nudge = 0; int channel = 0; };     // a key at a place in the song (nudge: samples of rounding)

struct Host
{
    Engine e;
    Settings s;
    Recorder r;
    double sr = 48000.0, bpm = 120.0, ppq = 0.0;
    int beats = 4, unit = 4;
    bool playing = true, looping = false;
    double loopStart = 0.0, loopEnd = 0.0;
    long long sample = 0;

    explicit Host (double rate = 48000.0) : sr (rate) { e.prepare (rate); }
    double qps() const { return bpm / 60.0 / sr; }

    void block (int n, const std::vector<InputEvent>& ev = {})
    {
        Block b;
        b.playing = playing; b.havePosition = true; b.looping = looping; b.ppq = ppq; b.bpm = bpm; b.sampleRate = sr;
        b.loopStart = loopStart; b.loopEnd = loopEnd; b.beats = beats; b.beatUnit = unit; b.numSamples = n;
        r.base = sample; r.size = n; r.lastOffset = 0;
        e.process (s, b, ev.data(), (int) ev.size(), r);
        sample += n;
        if (playing) ppq += n * qps();
        if (playing && looping && ppq >= loopEnd - 1.0e-9) ppq = loopStart + (ppq - loopEnd);
    }
    // Plays up to a place in the song. sizes: how big each block is.
    void playTo (double q, const std::function<int()>& sizes, const std::vector<KeyAt>& keys = {})
    {
        while (ppq < q - 1.0e-9)
        {
            int n = sizes();
            n = std::min (n, std::max (1, (int) std::llround ((q - ppq) / qps())));
            std::vector<InputEvent> ev;
            for (const auto& k : keys)
            {
                const long long o = std::llround ((k.q - ppq) / qps()) + k.nudge;
                if (o >= 0 && o < n) ev.push_back ({ (int) o, k.on ? InputEvent::noteOn : InputEvent::noteOff, (std::uint8_t) k.channel, (std::uint8_t) k.note });
            }
            std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
            block (n, ev);
        }
    }
    void stop() { playing = false; block (64); }
};

static std::function<int()> fixed (int n) { return [n] { return n; }; }
static std::function<int()> mixed (unsigned seed)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [g] { static const int sizes[] = { 1, 7, 16, 32, 64, 100, 128, 256, 333, 512, 1024, 2048 }; return sizes[(*g)() % 12]; };
}

struct NoteEv { double q; int ch, pitch, vel; };
static std::vector<NoteEv> notesOf (const Host& h, double startQ, long long startSample = 0)
{
    std::vector<NoteEv> v;
    for (const auto& e : h.r.all) if (e.kind == 'n') v.push_back ({ startQ + (double) (e.at - startSample) * h.qps(), e.channel, e.number, e.value });
    return v;
}
// The same notes at the same places in the song (to within two samples)?
static bool sameNotes (const std::vector<NoteEv>& a, const std::vector<NoteEv>& b, double tol, const char* what)
{
    if (a.size() != b.size()) { std::printf ("   %s: %d against %d note messages\n", what, (int) a.size(), (int) b.size()); return false; }
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs (a[i].q - b[i].q) > tol || a[i].ch != b[i].ch || a[i].pitch != b[i].pitch || a[i].vel != b[i].vel)
        {
            std::printf ("   %s: message %d: %.5f %d/%d against %.5f %d/%d\n", what, (int) i, a[i].q, a[i].pitch, a[i].vel, b[i].q, b[i].pitch, b[i].vel);
            return false;
        }
    return true;
}
static int leftOn (const std::vector<Ev>& all)
{
    std::map<std::pair<int, int>, bool> on;
    for (const auto& e : all) if (e.kind == 'n') on[{ e.channel, e.number }] = e.value > 0;
    int n = 0;
    for (auto& k : on) n += k.second ? 1 : 0;
    return n;
}


static Settings randomSettings (std::mt19937& g)
{
    Settings s;
    s.step = (int) (g() % kNumSteps); s.restart = (int) (g() % kNumRestarts); s.order = (int) (g() % 2);
    s.source = (int) (g() % kNumSources); s.shape = (int) (g() % kNumShapes); s.rate = (int) (g() % kNumRates);
    s.level = (int) (g() % 101); s.offset = (int) (g() % 101) - 50; s.linear = (int) (g() % 101); s.nonlinear = (int) (g() % 101);
    s.scale = (int) (g() % 28); s.key = (int) (g() % 12); s.notes = (int) (g() % 3); s.lowest = 12 + (int) (g() % 61); s.range = 1 + (int) (g() % 6);
    for (int i = 0; i < kVoices; ++i)
    {
        s.on[i] = g() % 5 != 0; s.octave[i] = (int) (g() % 7) - 3; s.velocity[i] = 1 + (int) (g() % 127); s.channel[i] = 1 + (int) (g() % 4);
        s.ccOn[i] = g() % 2 != 0; s.cc[i] = (int) (g() % 32);
    }
    s.plays = (int) (g() % 3); s.lengthPercent = 5 + (int) (g() % 96); s.ccChannel = 1 + (int) (g() % 16);
    return s;
}
static std::vector<Ev> onsOf (const std::vector<Ev>& all, int channel = 0)
{
    std::vector<Ev> v;
    for (const auto& e : all) if (e.kind == 'n' && e.value > 0 && (channel == 0 || e.channel == channel)) v.push_back (e);
    return v;
}
static double volts (Volt v) { return (double) v / (double) kVolt; }

// ------------------------------------------------------------------------------------------------ 1. the loop

// A second copy, in floating point, written from the public-domain VCV version (Michael Hetrick, CC0): what its process() does
// on each clock, with nothing in socket 3.
struct VcvCopy
{
    int stage = 0;
    double outs[4] = {};
    static double squidDiode (double in)
    {
        const double sign = in > 0.0 ? 1.0 : -1.0, d = std::fabs (in * 0.1) - 0.667, d2 = d + std::fabs (d);
        return d2 * d2 * sign * (0.0432477 * 28.0 * 10.0);
    }
    static double clamp (double v, double most) { return v > most ? most : (v < -most ? -most : v); }
    static double push (double x, double nonlinearKnob) { return -0.7 * clamp (squidDiode (x * nonlinearKnob), 9.0); }
    void clock (double in1, double linearKnob, double nonlinearKnob)
    {
        if (stage == 0) outs[0] = clamp (in1 + outs[3] * linearKnob + push (outs[3], nonlinearKnob), 10.0);
        else outs[stage] = outs[stage - 1];
        stage = (stage + 1) % 4;
    }
};

static void testLoop()
{
    double worst = 0.0;
    for (int knob = 0; knob <= 100; ++knob)
        for (int i = -2000; i <= 2000; ++i)
        {
            const double x = i / 200.0;
            const double mine = volts (push ((Volt) std::llround (x * (double) kVolt), knob)), theirs = VcvCopy::push (x, (20.0 + knob) / 30.0);
            worst = std::max (worst, std::fabs (mine - theirs));
        }
    CHECK (worst < 1.0e-5, "the push is the VCV version's formula (worst difference %.2e V)", worst);
    for (int i = -100; i <= 100; ++i) CHECK (push (i * kVolt / 10, 0) == 0, "Nonlinear at 0 %% is exactly off (%d)", i);
    CHECK (push (10 * kVolt, 1) < 0 && push (-10 * kVolt, 1) > 0, "and it begins right above 0 %%, pushing the other way");
    double before = 0.0;
    for (int knob = 0; knob <= 100; ++knob) { const double p = -volts (push (4 * kVolt, knob)); CHECK (p >= before && p <= 6.3 + 1e-6, "more knob, more push (%d)", knob); before = p; }

    // Clock by clock against the copy, at every kind of setting. In a chaotic loop the smallest difference grows (the copy is in
    // floating point), so the copy is put back on our values every 16 clocks: every round of the way is compared.
    std::mt19937 g (1);
    double most = 0.0;
    for (int round = 0; round < 4000; ++round)
    {
        const int linear = (int) (g() % 101), nonlinear = (int) (g() % 101);
        const double offset = (double) (g() % 101) / 10.0 - 5.0, amp = (double) (g() % 50) / 10.0; const int len = 2 + (int) (g() % 14);
        VcvCopy a; Stages b;
        for (int n = 0; n < 1600; ++n)
        {
            if (n % 16 == 0) for (int i = 0; i < 4; ++i) a.outs[i] = volts (b.v[i]);
            const auto in = (Volt) std::llround ((offset + amp * std::sin (6.283185307179586 * (n / 4 % len) / len)) * (double) kVolt);
            a.clock (volts (in), linear / 100.0, (20.0 + nonlinear) / 30.0);
            const unsigned moved = b.step (n, false, true, in, linear, nonlinear);
            CHECK (moved == 1u << (n % 4), "one stage a clock, in turn");
            for (int i = 0; i < 4; ++i) most = std::max (most, std::fabs (a.outs[i] - volts (b.v[i])));
        }
    }
    CHECK (most < 1.0e-4, "every clock as the VCV copy (worst %.2e V)", most);
    std::printf ("against the VCV copy: 4000 settings, 6.4 million clocks, worst difference %.1e V\n", most);

    // Both feedback knobs at zero: an echo. No input: silence at 0 V, whatever the knobs.
    Stages e;
    for (int n = 0; n < 400; ++n)
    {
        const Volt in = randomAt (n / 4) * 5;
        e.step (n, false, true, in, 0, 0);
        CHECK (e.v[0] == in && (n < 4 || e.v[n % 4] == (n % 4 == 0 ? in : e.v[n % 4 - 1])), "no feedback: an echo");
    }
    for (int k = 0; k <= 100; k += 5) { Stages z; for (int n = 0; n < 100; ++n) z.step (n, k % 2 != 0, true, 0, k, k); CHECK (z.v[0] == 0 && z.v[3] == 0, "no input: 0 V"); }
    // Classic: every stage moves on every step; with a still input it holds the same values as Module.
    Stages c, m; bool same = true;
    for (int n = 0; n < 4000; ++n) { c.step (n, true, true, 2 * kVolt, 90, 60); m.step (n, false, true, 2 * kVolt, 90, 60); for (int i = 0; i < 4; ++i) same = same && (n < 4 || c.v[i] == m.v[i]); }
    CHECK (same, "with a still input, Classic and Module are the same");
    Stages q; Volt last[4] = {};
    for (int n = 0; n < 100; ++n) { const Volt in = randomAt (n); q.step (n, true, true, in, 0, 0); CHECK (q.v[0] == in && q.v[1] == last[0] && q.v[2] == last[1] && q.v[3] == last[2], "Classic: every stage on"); for (int i = 0; i < 4; ++i) last[i] = q.v[i]; }

    // The LFO's shapes.
    double off = 0.0;
    for (int i = 0; i < 100000; ++i) off = std::max (off, std::fabs (volts (shapeAt (shapeSine, i, 100000)) - std::sin (6.283185307179586 * i / 100000.0)));
    CHECK (off < 1.0e-6, "the sine (worst %.2e)", off);
    CHECK (shapeAt (shapeTriangle, 1, 4) == kVolt && shapeAt (shapeTriangle, 3, 4) == -kVolt && shapeAt (shapeTriangle, 0, 4) == 0 && shapeAt (shapeSawUp, 0, 4) == -kVolt && shapeAt (shapeSawUp, 2, 4) == 0
           && shapeAt (shapeSawDown, 0, 4) == kVolt && shapeAt (shapeSquare, 1, 4) == kVolt && shapeAt (shapeSquare, 2, 4) == -kVolt, "the other shapes");
    double sum = 0.0, lo = 9.0, hi = -9.0;
    for (int i = 0; i < 10000; ++i) { const double r = volts (randomAt (i)); sum += r; lo = std::min (lo, r); hi = std::max (hi, r); }
    CHECK (std::fabs (sum / 10000.0) < 0.02 && lo < -0.99 && hi > 0.99 && lo >= -1.0 && hi <= 1.0, "Random is spread evenly over -1..1");
}

// ------------------------------------------------------------------------------------------------ 2. the same on every processor

// Every value, note and place of 400 random settings, boiled down to one number. The number is written here: Linux, Apple Silicon
// and Intel must all arrive at it, bit for bit.
static void testFingerprint()
{
    std::uint64_t f = 1469598103934665603u;
    auto add = [&f] (std::int64_t v) { for (int i = 0; i < 8; ++i) { f ^= (std::uint64_t) (v >> (8 * i)) & 0xFFu; f *= 1099511628211u; } };
    std::mt19937 g (42);
    long long steps = 0, notes = 0;
    for (int round = 0; round < 400; ++round)
    {
        Host h; h.s = randomSettings (g);
        if (round % 2) { h.s.linear = 85 + (int) (g() % 16); h.s.nonlinear = 40 + (int) (g() % 61); }        // half of them chaotic
        h.s.step = step8 + (int) (g() % 5); h.bpm = 60.0 + (double) (g() % 180);
        unsigned seen = 0;
        while (h.ppq < 64.0)
        {
            h.block (256);
            if (h.e.stepsPlayed() == seen) continue;
            seen = h.e.stepsPlayed(); ++steps;
            for (int i = 0; i < 4; ++i) add (h.e.stages().v[i]);
        }
        for (const auto& e : h.r.all) { add (e.at); add (e.kind); add (e.channel * 65536 + e.number * 256 + e.value); notes += e.kind == 'n'; }
    }
    std::printf ("fingerprint: %016llx over %lld steps and %lld note messages\n", (unsigned long long) f, steps, notes);
    CHECK (f == 0x4f0470d29403c621u, "this processor and compiler give exactly the values of every other (%016llx)", (unsigned long long) f);
}

// ------------------------------------------------------------------------------------------------ 3. the same place plays the same notes

// The notes from a place in the song on, played from there or from further back.
static void testSamePlace()
{
    std::mt19937 g (3);
    int compared = 0;
    long long total = 0;
    for (int round = 0; round < 260; ++round)
    {
        Settings s = randomSettings (g);
        if (round % 3 == 0) { s.linear = 90 + (int) (g() % 11); s.nonlinear = 50 + (int) (g() % 51); s.step = step16; s.restart = (int) (g() % 2) * restart16; }
        const double end = 40.0;
        Host whole; whole.s = s; whole.playTo (end, fixed (512));
        const auto all = notesOf (whole, 0.0);
        for (int k = 0; k < 3; ++k)
        {
            const double from = (double) (g() % 32000) / 1000.0, rates[] = { 48000.0, 44100.0, 96000.0 };
            Host part (rates[k]); part.s = s; part.ppq = from;
            part.playTo (end, k == 0 ? fixed (64) : (k == 1 ? fixed (1024) : mixed ((unsigned) round)));
            // from the next restart or, with notes that last, from the first turn of every voice on: compare the strikes
            const double settled = from + 4.0 * (double) stepTicks (s.step, 19200) / 4800.0 + 0.01;
            std::vector<NoteEv> x, y;
            for (auto& n : all) if (n.vel > 0 && n.q >= settled && n.q < end - 0.01) x.push_back (n);
            for (auto& n : notesOf (part, from)) if (n.vel > 0 && n.q >= settled && n.q < end - 0.01) y.push_back (n);
            CHECK (sameNotes (x, y, 1.5e-4, "from the middle"), "round %d: from %.3f as from the beginning (step %d, restart %d, plays %d)", round, from, s.step, s.restart, s.plays);
            ++compared; total += (long long) x.size();
        }
        // what sounds right after starting in the middle is what would be sounding there
        if (s.plays == playsOnChange)
        {
            const double from = 7.3;
            Host a, b; a.s = b.s = s; a.playTo (from + 0.02, fixed (64)); b.ppq = from; b.playTo (from + 0.02, fixed (64));
            const double t = from * 4800.0 - 5.0, step = (double) stepTicks (s.step, 19200);
            if (std::fmod (t, step) < step - 60.0 && std::fmod (t, step) > 1.0) for (int i = 0; i < 4; ++i) CHECK (a.e.soundingPitch (i) == b.e.soundingPitch (i), "round %d: voice %d sounds as if played from the beginning (%d, %d)", round, i + 1, a.e.soundingPitch (i), b.e.soundingPitch (i));
        }
    }
    std::printf ("same place, same notes: %d starts, %lld notes, three sample rates, block sizes 1 to 2048\n", compared, total);
    // A control moved while playing: from the next restart on, and wherever the settings are the same, the same notes.
    for (int round = 0; round < 60; ++round)
    {
        const Settings s = randomSettings (g);
        Host a, b; a.s = b.s = s;
        for (int i = 0; i < 20; ++i) { b.s = randomSettings (g); b.playTo (0.7 * (i + 1), fixed (128)); }
        b.s = s; b.playTo (14.4, fixed (128)); a.playTo (14.4, fixed (128));
        for (int i = 0; i < 4 * 4; ++i) { a.playTo (14.4 + i * 4.0, fixed (128)); b.playTo (14.4 + i * 4.0, fixed (128)); }
        if (s.source == sourceKeys) continue;
        bool same = a.e.stepInStretch() == b.e.stepInStretch(); for (int i = 0; i < 4; ++i) same = same && a.e.stages().v[i] == b.e.stages().v[i];
        CHECK (same, "round %d: after every control was moved and moved back, the stages are what they would have been", round);
    }
}

static void testCycleAndJumps()
{
    std::mt19937 g (2);
    for (int round = 0; round < 80; ++round)
    {
        Settings s = randomSettings (g);
        const double a = (double) (g() % 8), len = 1.0 + (double) (g() % 12) * 0.5;
        Host h;
        h.s = s; h.looping = true; h.loopStart = a; h.loopEnd = a + len; h.ppq = a;
        const auto sizes = mixed ((unsigned) round);
        // four times round, by samples
        const long long lap = std::llround (len / h.qps());
        while (h.sample < lap * 4) h.block ((int) std::min ((long long) sizes(), lap * 4 - h.sample));
        std::vector<Ev> laps[4];
        for (auto e : h.r.all) if (e.kind == 'n' && e.value > 0) { const int k = (int) std::min (3LL, e.at / lap); e.at -= k * lap; laps[k].push_back (e); }
        for (int k = 1; k < 4; ++k)
        {
            bool same = laps[k].size() == laps[0].size();
            for (size_t i = 0; same && i < laps[0].size(); ++i) same = std::llabs (laps[k][i].at - laps[0][i].at) <= 2 && laps[k][i].number == laps[0][i].number;
            CHECK (same, "round %d: time round %d plays the same notes (%d, %d)", round, k + 1, (int) laps[0].size(), (int) laps[k].size());
        }
        h.stop();
        CHECK (leftOn (h.r.all) == 0, "cycle: nothing left on");

        // a jump: as if started there
        Host j; j.s = s; j.playTo (3.3, fixed (256));
        const double to = (double) (g() % 20);
        j.ppq = to; const long long from = j.sample; const size_t mark = j.r.all.size();
        j.playTo (to + 8.0, fixed (256));
        Host k; k.s = s; k.ppq = to; k.playTo (to + 8.0, fixed (256));
        std::vector<Ev> x, y;
        for (size_t i = mark; i < j.r.all.size(); ++i) { auto e = j.r.all[i]; e.at -= from; if (e.kind == 'n' && e.value > 0) x.push_back (e); }
        for (auto& e : k.r.all) if (e.kind == 'n' && e.value > 0) y.push_back (e);
        CHECK (x == y, "round %d: a jump plays what a start there plays (%d, %d)", round, (int) x.size(), (int) y.size());
        j.stop();
        CHECK (leftOn (j.r.all) == 0, "jump: nothing left on");
    }
}


static void testTempoAndBars()
{
    // The tempo sweeps while playing: every step exactly once.
    Host h; h.s.step = step16; h.s.restart = restartOff; h.s.plays = playsEveryStep;
    const auto sizes = mixed (5);
    while (h.ppq < 64.0) { h.bpm = 120.0 + 70.0 * std::sin (h.ppq * 0.7); h.block (sizes()); }
    CHECK (h.e.stepsPlayed() == 256 || h.e.stepsPlayed() == 257, "tempo changes: %u steps in 16 bars of 1/16", h.e.stepsPlayed());
    h.stop();
    CHECK (leftOn (h.r.all) == 0, "tempo changes: nothing left on");
    // Every step length and restart in 4/4, 3/4 and 7/8: a restart where it should be, and four voices one step apart after it.
    for (int beats : { 4, 3, 7 }) for (int step = 0; step < kNumSteps; ++step) for (int restart = restart1; restart < kNumRestarts; ++restart)
    {
        Host t; t.beats = beats; t.unit = beats == 7 ? 8 : 4; t.s.step = step; t.s.restart = restart; t.bpm = 300.0;
        const Tick bar = (Tick) 4800 * 4 * beats / t.unit, every = restartTicks (restart, bar), len = stepTicks (step, bar);
        const Tick place = every * (1 + (Tick) (restart % 2)) ;
        t.ppq = (double) place / 4800.0 - 0.6; t.playTo ((double) place / 4800.0 + 0.002, fixed (128));
        CHECK (t.e.stretchStart() == place && t.e.stepInStretch() == 0 && t.e.stages().filled[0] && ! t.e.stages().filled[1], "%d/%d step %d restart %d: it begins again at bar %lld", beats, t.unit, step, restart, (long long) (place / bar) + 1);
        const Stages want = t.e.stagesAt (t.s, bar, place + std::min (every, 5 * len) - 1);
        CHECK (want.filled[0], "and goes on");
    }
    // Before bar 1 (a count-in) it plays too.
    Host c; c.ppq = -4.0; c.playTo (0.0, fixed (256)); CHECK (onsOf (c.r.all).size() > 4, "a count-in plays");
}

// ------------------------------------------------------------------------------------------------ 4. notes

static void testNotes()
{
    // Which notes are allowed, typed in from music theory: a scale, its triad, its seventh.
    auto bits = [] (std::initializer_list<int> l) { unsigned m = 0; for (int n : l) m |= 1u << n; return m; };
    struct Want { const char* scale; unsigned triad, seventh; };
    const Want wants[] = {
        { "Major (Ionian)", bits ({ 0, 4, 7 }), bits ({ 0, 4, 7, 11 }) }, { "Dorian", bits ({ 0, 3, 7 }), bits ({ 0, 3, 7, 10 }) },
        { "Mixolydian", bits ({ 0, 4, 7 }), bits ({ 0, 4, 7, 10 }) }, { "Aeolian (Natural Minor)", bits ({ 0, 3, 7 }), bits ({ 0, 3, 7, 10 }) },
        { "Locrian", bits ({ 0, 3, 6 }), bits ({ 0, 3, 6, 10 }) }, { "Harmonic Minor", bits ({ 0, 3, 7 }), bits ({ 0, 3, 7, 11 }) },
        { "Major Pentatonic", bits ({ 0, 4, 7 }), bits ({ 0, 4, 7, 9 }) }, { "Minor Pentatonic", bits ({ 0, 3, 7 }), bits ({ 0, 3, 7, 10 }) },
        { "Blues", bits ({ 0, 3, 7 }), bits ({ 0, 3, 7, 10 }) }, { "In Sen", bits ({ 0, 5, 7 }), bits ({ 0, 5, 7, 10 }) },
        { "Whole Tone", bits ({ 0, 4, 6 }), bits ({ 0, 4, 6, 10 }) }, { "Chromatic", bits ({ 0, 4, 7 }), bits ({ 0, 4, 7, 10 }) } };
    int found = 0;
    for (int i = 0; i < scales::kNumScales; ++i)
    {
        unsigned all = 0; for (int k = 0; k < scales::kScales[i].count; ++k) all |= 1u << scales::kScales[i].notes[(size_t) k];
        const unsigned t = allowedNotes (i, notesTriad), v = allowedNotes (i, notesSeventh);
        CHECK (allowedNotes (i, notesScale) == all, "%s: the whole scale", scales::kScales[i].name);
        int nt = 0, nv = 0; for (int k = 0; k < 12; ++k) { nt += (t >> k) & 1; nv += (v >> k) & 1; }
        CHECK ((t & ~all) == 0 && (v & ~all) == 0 && nt == 3 && nv == 4 && (t & ~v) == 0 && (t & 1), "%s: chord notes are three and four notes of the scale", scales::kScales[i].name);
        for (auto& w : wants) if (std::string (w.scale) == scales::kScales[i].name) { ++found; CHECK (t == w.triad && v == w.seventh, "%s: its triad and seventh (%x, %x)", w.scale, t, v); }
    }
    CHECK (found == 12 && scales::kNumScales == 28, "28 scales");

    // The nearest allowed note, against a search written another way.
    std::mt19937 g (9);
    for (int round = 0; round < 60000; ++round)
    {
        const Settings s = randomSettings (g);
        const Volt v = randomAt (round) * 10;
        const double place = s.lowest + (volts (v) + 10.0) / 20.0 * 12.0 * s.range;
        const unsigned allowed = allowedNotes (s.scale, s.notes);
        double best = 1.0e9; int note = -1;
        for (int n = std::min (127, s.lowest + 12 * s.range); n >= s.lowest; --n)
            if ((allowed >> ((n - s.key + 120) % 12)) & 1u) if (std::fabs (n - place) <= best + 1.0e-9) { best = std::fabs (n - place); note = n; }
        const int p = noteFor (v, s);
        CHECK (p == note, "the nearest note of the scale (%d, %d at %.4f)", p, note, place);
        const int q = voicePitch (v, 1, s);
        CHECK (q >= 0 && q <= 127 && (q - p) % 12 == 0 && (p + 12 * s.octave[1] < 0 || p + 12 * s.octave[1] > 127 || q == p + 12 * s.octave[1]), "moved by its octave");
    }
    // With both knobs and the offset at zero, a key inside the range comes back as itself, in every range.
    for (int range = 1; range <= 6; ++range) for (int low = 12; low <= 72; ++low)
    {
        Settings s; s.scale = 27; s.lowest = low; s.range = range;
        for (int n = low; n <= std::min (127, low + 12 * range); ++n) CHECK (noteFor (keyVolts (n, s), s) == n, "key %d comes back as itself (%d)", n, noteFor (keyVolts (n, s), s));
        CHECK (noteFor (-kLimit, s) == low && noteFor (kLimit, s) == std::min (127, low + 12 * range), "the ends of the range");
    }

    // First load: four voices, in key, one step apart, each playing what the one before played, an octave rule apart.
    Host h; h.playTo (32.0, fixed (256));
    std::vector<Ev> v[4]; for (int i = 0; i < 4; ++i) v[i] = onsOf (h.r.all, i + 1);
    for (int i = 0; i < 4; ++i)
    {
        CHECK (v[i].size() == 16, "first load: voice %d plays %d notes in 8 bars", i + 1, (int) v[i].size());
        for (auto& e : v[i]) CHECK ((allowedNotes (5, 0) >> (e.number % 12)) & 1u, "in key (%d)", e.number);
        for (size_t k = 0; i > 0 && k < std::min (v[0].size(), v[i].size()); ++k) CHECK (v[i][k].number - 12 * h.s.octave[i] == v[0][k].number && std::llabs (v[i][k].at - v[0][k].at - 12000 * i) <= 1, "voice %d follows voice 1, %d steps later", i + 1, i);
    }
    std::set<int> different; for (auto& e : v[0]) different.insert (e.number);
    std::printf ("defaults: %d notes in 8 bars, %d different ones in each voice\n", (int) onsOf (h.r.all).size(), (int) different.size());
    CHECK (different.size() >= 10, "first load is a melody (%d different notes)", (int) different.size());

    // Plays and Length.
    for (int order = 0; order < 2; ++order) for (int length : { 5, 50, 100 }) for (int plays = 0; plays < kNumPlays; ++plays)
    {
        Host p; p.s.order = order; p.s.plays = plays; p.s.lengthPercent = length; p.s.restart = restartOff;
        p.playTo (16.0, mixed ((unsigned) length));
        const double turn = order == orderModule ? 2.0 : 0.5, step = 0.5;
        for (int ch = 1; ch <= 4; ++ch)
        {
            double on = -1.0, lastOn = -1.0; int pitch = -1, count = 0, wrong = 0, last = -1;
            for (auto& n : notesOf (p, 0.0))
            {
                if (n.ch != ch) continue;
                if (n.vel > 0)
                {
                    wrong += on >= 0.0;                                                              // the old one ends first
                    if (plays == playsOnChange) wrong += n.pitch == last;                            // only a change
                    else if (lastOn >= 0.0) wrong += std::fabs (n.q - lastOn - (plays == playsOnTurn ? turn : step)) > 1.0e-4;
                    on = lastOn = n.q; pitch = last = n.pitch; ++count;
                }
                else
                {
                    wrong += n.pitch != pitch || on < 0.0;
                    if (plays != playsOnChange) wrong += std::fabs (n.q - on - (plays == playsOnTurn ? turn : step) * length / 100.0) > 1.0e-4;
                    on = -1.0;
                }
            }
            CHECK (wrong == 0 && count > 4, "order %d plays %d length %d voice %d: every note where and as long as it should be (%d notes, %d wrong)", order, plays, length, ch, count, wrong);
        }
    }

    // Changing controls while a note sounds: it is ended on the channel and pitch it began with; a voice switched off ends at once.
    Host x; x.s.restart = restartOff; x.playTo (3.1, fixed (64));
    const int was = x.e.soundingPitch (0); CHECK (was >= 0, "voice 1 sounds");
    x.s.octave[0] = 2; x.s.channel[0] = 9; x.s.scale = 27; x.r.all.clear(); x.playTo (3.4, fixed (64)); CHECK (onsOf (x.r.all, 9).empty() && x.e.soundingPitch (0) == was, "a sounding note stays until the voice's next turn");
    x.playTo (4.1, fixed (64));
    bool ended = false; for (auto& e : x.r.all) ended = ended || (e.kind == 'n' && e.channel == 1 && e.number == was && e.value == 0); CHECK (ended && onsOf (x.r.all, 9).size() == 1, "then it ends where it began and the new one starts");
    x.s.on[0] = false; x.r.all.clear(); x.block (64); CHECK (! x.e.isSounding (0) && x.r.all.size() == 1 && x.r.all[0].value == 0, "a voice switched off ends at once");
    // Two voices on one note and one channel.
    Host t; for (int i = 0; i < 4; ++i) { t.s.channel[i] = 1; t.s.octave[i] = 0; } t.s.level = 0; t.s.linear = t.s.nonlinear = 0; t.playTo (6.0, fixed (64));
    CHECK (onsOf (t.r.all).size() == 4, "four voices on one note: four strikes"); t.stop(); CHECK (leftOn (t.r.all) == 0, "and none is left");
}

// ------------------------------------------------------------------------------------------------ 5. keys

static void testKeys()
{
    // Keys on the grid, with the host rounding them a sample either way, at any block size and rate: always the same notes.
    for (int source : { sourceKeys, sourceLfoAndKeys }) for (int order : { orderModule, orderClassic }) for (int restart : { restart1, restartOff })
    {
        std::vector<NoteEv> want;
        for (int variant = 0; variant < 12; ++variant)
        {
            std::vector<KeyAt> keys;
            for (int i = 1; i < 30; ++i)
            {
                const int note = 50 + (i * 5) % 24, len = 1 + i % 4;
                keys.push_back ({ i * 0.5, true, note, variant % 3 - 1 }); keys.push_back ({ i * 0.5 + 0.25 * len, false, note, (variant + 1) % 3 - 1 });
            }
            Host h (variant < 9 ? 48000.0 : 44100.0); h.s.source = source; h.s.order = order; h.s.restart = restart; h.s.step = step8; h.s.linear = 95; h.s.nonlinear = 70;
            h.playTo (15.9, variant < 3 ? fixed (512) : (variant < 6 ? fixed (32) : mixed ((unsigned) variant)), keys);
            const auto v = notesOf (h, 0.0);
            if (variant == 0) { want = v; CHECK (v.size() > 8, "keys make notes (%d)", (int) v.size()); }
            else CHECK (sameNotes (want, v, 1.2e-4, "keys on the grid"), "source %d order %d restart %d: rounding variant %d", source, order, restart, variant);
        }
    }
    auto echo = [] (Host& h) { h.s.source = sourceKeys; h.s.linear = h.s.nonlinear = h.s.offset = 0; h.s.scale = 27; h.s.restart = restartOff; for (int i = 0; i < 4; ++i) h.s.octave[i] = 0; };
    {   // a canon of the keys themselves
        for (int nudge = -1; nudge <= 1; ++nudge)
        {
            Host h; echo (h); h.playTo (12.0, fixed (64), { { 2.0, true, 60, nudge }, { 2.2, false, 60, nudge }, { 6.0, true, 67, nudge }, { 6.1, false, 67, nudge } });
            for (int ch = 1; ch <= 4; ++ch)
            {
                std::vector<NoteEv> n; for (auto& e : notesOf (h, 0.0)) if (e.ch == ch && e.vel > 0) n.push_back (e);
                CHECK (n.size() == 2 && n[0].pitch == 60 && n[1].pitch == 67 && std::fabs (n[0].q - 2.0 - 0.5 * (ch - 1)) < 0.002 && std::fabs (n[1].q - 6.0 - 0.5 * (ch - 1)) < 0.002, "voice %d echoes the keys, %d steps later (rounding %d)", ch, ch - 1, nudge);
            }
        }
        Host s; echo (s); s.playTo (16.0, fixed (256)); CHECK (onsOf (s.r.all).empty(), "Source Keys and no key: silence");
    }
    {   // between two turns: the next turn takes it, and it stays until the next key; a restart forgets it unless it is held
        Host h; echo (h); h.playTo (1.9, fixed (64), { { 0.3, true, 60 }, { 0.4, false, 60 } }); CHECK (! h.e.stages().filled[0], "not before stage 1's next turn");
        h.playTo (2.1, fixed (64)); CHECK (h.e.soundingPitch (0) == 60, "then it counts"); h.playTo (30.0, fixed (64)); CHECK (h.e.soundingPitch (0) == 60 && h.e.soundingPitch (3) == 60, "and stays");
        for (bool held : { false, true })
        {
            Host r; echo (r); r.s.restart = restart1; std::vector<KeyAt> k { { 1.0, true, 60 } }; if (! held) k.push_back ({ 3.0, false, 60 });
            r.playTo (3.9, fixed (64), k); CHECK (r.e.soundingPitch (0) == 60, "sounding before the restart"); r.playTo (4.1, fixed (64)); CHECK (r.e.soundingPitch (0) == (held ? 60 : -1), "after it: %s", held ? "held, so it counts" : "forgotten");
        }
        Host p; echo (p); p.playing = false; p.block (64, { { 3, InputEvent::noteOn, 0, 64 } }); CHECK (p.r.all.empty(), "used keys are not heard, also when stopped"); p.playing = true; p.playTo (0.1, fixed (64)); CHECK (p.e.soundingPitch (0) == 64, "a key held while Play is pressed counts");
        Host c; echo (c); c.block (64, { { 0, InputEvent::noteOn, 0, 60 }, { 0, InputEvent::noteOn, 0, 64 }, { 0, InputEvent::noteOn, 0, 67 } }); c.block (512); CHECK (c.e.soundingPitch (0) == 67, "of a chord the last one counts (%d)", c.e.soundingPitch (0));
    }
    {   // the cycle: a key on its first step counts every time round, also when the host rounds it to just before; starting in the middle of a stretch
        for (int nudge = -1; nudge <= 1; ++nudge)
        {
            Host h; echo (h); h.s.order = orderClassic; h.looping = true; h.loopStart = 1.0; h.loopEnd = 3.0; h.ppq = 1.0;
            int seen = 0; unsigned steps = 0;
            for (int i = 0; i < 48000 * 4 / 64; ++i)
            {
                std::vector<InputEvent> ev;
                const long long lap = 48000, at = h.sample % lap;
                for (int shift : { 0, 48000 }) { const long long on = nudge + shift - at, off = nudge + 9000 + shift - at; if (on >= 0 && on < 64 && h.sample + on >= 0) ev.push_back ({ (int) on, InputEvent::noteOn, 0, 60 }); if (off >= 0 && off < 64) ev.push_back ({ (int) off, InputEvent::noteOff, 0, 60 }); }
                h.block (64, ev);
                if (h.e.stepsPlayed() != steps) { steps = h.e.stepsPlayed(); if (h.e.lastStepTick() == 4800) seen += h.e.stages().filled[0]; }
            }
            CHECK (seen >= 3, "a key on the first step of a cycle counts every time round (rounding %d: %d of 4)", nudge, seen);
        }
    }
    {   // the same after a setting changes: the keys of this stretch are remembered
        Host a, b; for (auto* h : { &a, &b }) { h->s.source = sourceLfoAndKeys; h->s.restart = restartOff; }
        const std::vector<KeyAt> k { { 1.2, true, 60 }, { 1.4, false, 60 }, { 3.2, true, 43 }, { 3.4, false, 43 }, { 5.0, true, 70 }, { 5.4, false, 70 } };
        a.playTo (6.2, fixed (64), k); b.playTo (4.0, fixed (64), k); b.s.linear = 20; b.playTo (6.2, fixed (64), k); b.s.linear = a.s.linear; a.playTo (12.0, fixed (64)); b.playTo (12.0, fixed (64));
        bool same = true; for (int i = 0; i < 4; ++i) same = same && a.e.stages().v[i] == b.e.stages().v[i]; CHECK (same, "a knob moved and moved back: the keys played before still count");
    }
}

static void testPassing()
{
    // What the source does not use goes on; everything that is not a key goes on always.
    for (int source = 0; source < kNumSources; ++source) for (bool playing : { false, true })
    {
        Host h; h.s.source = source; h.playing = playing; for (auto& o : h.s.on) o = false; h.block (512);
        h.r.all.clear();
        h.block (512, { { 1, InputEvent::other, 0, 0 }, { 5, InputEvent::noteOn, 2, 60 }, { 5, InputEvent::other, 0, 0 }, { 100, InputEvent::noteOff, 2, 60 }, { 511, InputEvent::other, 1, 0 } });
        std::vector<int> got; for (auto& e : h.r.all) if (e.kind == 'p') got.push_back (e.number);
        const bool uses = h.s.usesKeys();
        CHECK (got == (uses ? std::vector<int> { 0, 2, 4 } : std::vector<int> { 0, 1, 2, 3, 4 }), "source %d: what passes", source);
    }
    {   // a key on a voice's own note and channel: letting it go does not cut the voice, and the voice ending does not cut the key
        Host v; v.s.level = 0; v.s.linear = v.s.nonlinear = 0; v.s.restart = restartOff; v.block (512); const int p = v.e.soundingPitch (0);
        v.block (512, { { 0, InputEvent::noteOn, 0, (std::uint8_t) p }, { 300, InputEvent::noteOff, 0, (std::uint8_t) p } }); int ends = 0; for (auto& e : v.r.all) ends += (e.kind == 'n' && e.value == 0) || (e.kind == 'p' && e.number == 1); CHECK (ends == 0 && v.e.soundingPitch (0) == p, "the voice goes on");
        v.r.all.clear(); v.stop(); CHECK (leftOn (v.r.all) == 0 && v.r.all.size() == 1, "and ends its note itself");
    }
    // The source changes while a key is down: its end still arrives.
    Host h; h.block (256, { { 0, InputEvent::noteOn, 0, 60 } }); h.s.source = sourceKeys; h.r.all.clear(); h.block (256, { { 9, InputEvent::noteOff, 0, 60 } });
    int passed = 0; for (auto& e : h.r.all) passed += e.kind == 'p'; CHECK (passed == 1, "a key that went on is also ended");
}

// ------------------------------------------------------------------------------------------------ 6. presets, CC

static void testPresets()
{
    std::set<std::vector<int>> tunes;
    for (int i = 0; i < presets::kNum; ++i)
    {
        Host h; h.s = presets::make (i); h.playTo (64.0 * 4.0, fixed (512));
        const auto on = onsOf (h.r.all);
        std::vector<int> perBar (64, 0), tune; std::set<int> different; int loudest = 0;
        for (auto& e : on) { ++perBar[(size_t) std::min (63LL, e.at / 96000)]; different.insert (e.number % 128); if (tune.size() < 60) tune.push_back (e.number); loudest = std::max (loudest, e.value); }
        int empty = 0; for (int k = 0; k < 64; k += 2) empty += perBar[(size_t) k] + perBar[(size_t) k + 1] == 0;
        CHECK (empty == 0, "%s plays in every two bars (%d empty)", presets::kNames[i], empty);
        CHECK (different.size() >= 6, "%s: %d different notes", presets::kNames[i], (int) different.size());
        CHECK (tunes.insert (tune).second, "%s is its own", presets::kNames[i]);
        int lo = 127, hi = 0; for (auto& e : on) { lo = std::min (lo, e.number); hi = std::max (hi, e.number); }
        CHECK (lo >= 24 && hi <= 108, "%s stays on the keyboard (%d to %d)", presets::kNames[i], lo, hi);
        Settings mine; mine.scale = 12; mine.key = 7; mine.ccChannel = 3; mine.ccOn[2] = true; mine.cc[1] = 9; mine.channel[3] = 12;
        const auto a = presets::apply (i, mine);
        CHECK (a.scale == 12 && a.key == 7 && a.ccChannel == 3 && a.ccOn[2] && a.cc[1] == 9 && a.channel[3] == 12 && a.linear == presets::make (i).linear, "%s leaves Scale, Key, channels and CC alone", presets::kNames[i]);
    }
    std::printf ("presets: %d, each plays in every two of 64 bars and is its own tune\n", presets::kNum);
}

static void testValues()
{
    CHECK (ccValue (-kLimit) == 0 && ccValue (kLimit) == 16383 && std::abs (ccValue (0) - 8192) <= 1, "-10 V, 0 V and +10 V are 0, 50 and 100 %%");
    Host off; off.playTo (16.0, fixed (256)); int any = 0; for (auto& e : off.r.all) any += e.kind == 'c'; CHECK (any == 0, "first load: no CC");
    Host h; h.s.step = step16; for (auto& o : h.s.ccOn) o = true;
    std::map<int, int> coarse, value;
    long long bad = 0, sent = 0;
    while (h.ppq < 64.0)
    {
        const size_t mark = h.r.all.size();
        h.block (256);
        std::map<int, int> perBlock;
        for (size_t i = mark; i < h.r.all.size(); ++i)
        {
            const auto& e = h.r.all[i];
            if (e.kind != 'c') continue;
            ++sent;
            bad += e.channel != 9;
            for (int k = 0; k < 4; ++k) { if (e.number == 20 + k) coarse[k] = e.value; if (e.number == 52 + k) { value[k] = coarse[k] * 128 + e.value; ++perBlock[k]; } }
        }
        for (auto& p : perBlock) bad += p.second > 1;
        for (int k = 0; k < 4; ++k) if (h.e.stages().filled[k]) bad += std::abs (value[k] - ccValue (h.e.stages().v[k])) > 32;
    }
    CHECK (bad == 0 && sent > 500, "the CC on channel 9 follow the four stages (%lld messages, %lld wrong)", sent, bad);
    const size_t mark = h.r.all.size();
    h.stop(); for (int i = 0; i < 100; ++i) h.block (512);
    int cc = 0; for (size_t i = mark; i < h.r.all.size(); ++i) cc += h.r.all[i].kind == 'c'; CHECK (cc == 0, "Stop: the CCs stay where they are (%d)", cc);
    h.playing = true; h.s.ccOn[1] = false; h.r.all.clear(); h.playTo (h.ppq + 2.0, fixed (256));
    bool zero = false, others = false; for (auto& e : h.r.all) { if (e.kind == 'c' && e.number == 53) zero = e.value == 0; if (e.kind == 'c' && e.number == 52) others = true; }
    CHECK (zero && others, "an output switched off sends 0 once; Play sends the others afresh");
    h.r.all.clear(); h.playTo (h.ppq + 8.0, fixed (256)); int more = 0; for (auto& e : h.r.all) more += e.kind == 'c' && (e.number == 21 || e.number == 53); CHECK (more == 0, "and then nothing");
    h.s.ccChannel = 11; h.r.all.clear(); h.block (512); int old = 0, neu = 0; for (auto& e : h.r.all) if (e.kind == 'c') { if (e.channel == 9) old += e.value != 0; else neu += e.channel == 11; }
    CHECK (old == 0 && neu >= 2, "another channel: 0 on the old one, the values on the new one");
    h.s.cc[0] = 3; h.r.all.clear(); h.block (512); int zeros = 0, fresh = 0, wrong = 0; for (auto& e : h.r.all) if (e.kind == 'c') { zeros += (e.number == 20 || e.number == 52) && e.value == 0; wrong += (e.number == 20 || e.number == 52) && e.value != 0; fresh += e.number == 3 || e.number == 35; }
    CHECK (zeros >= 1 && fresh == 2 && wrong == 0, "another CC number: 0 on the old one, the value on the new one (%d, %d, %d)", zeros, fresh, wrong);
}

// ------------------------------------------------------------------------------------------------ 7. rough treatment

static int sounding (const Engine& e) { int n = 0; for (int i = 0; i < kVoices; ++i) n += e.isSounding (i); return n; }
static void testFuzz()
{
    std::mt19937 g (77);
    long long events = 0, notes = 0, left = 0;
    for (int round = 0; round < 300; ++round)
    {
        Host h; h.s = randomSettings (g); h.ppq = (double) (g() % 64) - 8.0;
        std::map<std::pair<int, int>, int> rx;                                  // what a synth has on: per channel and note
        std::map<std::pair<int, int>, bool> player;                             // keys down
        std::vector<InputEvent> ev;
        auto feed = [&]
        {
            for (const auto& e : h.r.all)
            {
                if (e.kind == 'n') { rx[{ e.channel, e.number }] = e.value > 0; ++notes; }
                if (e.kind == 'p')
                {
                    const auto& i = ev[(size_t) e.number];
                    if (i.type == InputEvent::noteOn) rx[{ i.channel + 1, i.note }] = 1;
                    if (i.type == InputEvent::noteOff) rx[{ i.channel + 1, i.note }] = 0;
                    if (i.type == InputEvent::allNotesOff) for (auto& k : rx) if (k.first.first == i.channel + 1) k.second = 0;
                }
            }
            h.r.all.clear();
        };
        for (int b = 0; b < 400; ++b)
        {
            const int n = (int) (g() % 10 == 0 ? g() % 3 : 1 + g() % 1500);
            ev.clear();
            std::vector<int> places;
            for (int k = (int) (g() % 4); k > 0 && n > 0; --k) places.push_back ((int) (g() % (unsigned) n));
            std::sort (places.begin(), places.end());
            for (int place : places)
            {
                const int ch = (int) (g() % 2), note = 40 + (int) (g() % 40); const bool down = player[{ ch, note }];
                InputEvent e { place, down ? InputEvent::noteOff : InputEvent::noteOn, (std::uint8_t) ch, (std::uint8_t) note };
                if (g() % 40 == 0) { e.type = InputEvent::allNotesOff; for (auto& p : player) if (p.first.first == ch) p.second = false; } else player[{ ch, note }] = ! down;
                ev.push_back (e); ++events;
            }
            if (g() % 12 == 0) { const auto keep = h.s; h.s = randomSettings (g); if (g() % 2) h.s.source = keep.source; }                    // often two voices on one channel
            if (g() % 30 == 0) h.playing = ! h.playing;
            if (g() % 40 == 0) h.ppq = (double) (g() % 64000) / 1000.0;
            if (g() % 50 == 0) { h.looping = ! h.looping; h.loopStart = std::floor (h.ppq); h.loopEnd = h.loopStart + (g() % 3 == 0 ? 0.05 : 2.0); }
            if (g() % 60 == 0) h.e.requestReset();
            if (g() % 70 == 0) h.e.prepare (h.sr);
            if (g() % 40 == 0) { h.r.lastOffset = 0; h.e.bypass (ev.data(), (int) ev.size(), h.r); feed(); CHECK (sounding (h.e) == 0, "bypass ends every voice"); }
            else { h.block (n, ev); feed(); }
        }
        // Let every key go, stop: nothing may be left on.
        ev.clear();
        for (auto& p : player) if (p.second) ev.push_back ({ 0, InputEvent::noteOff, (std::uint8_t) p.first.first, (std::uint8_t) p.first.second });
        h.playing = false; h.block (64, ev); feed();
        int stuck = 0; for (auto& k : rx) stuck += k.second;
        left += stuck;
        CHECK (stuck == 0 && sounding (h.e) == 0, "round %d: %d notes left on", round, stuck);
        CHECK (h.r.badOffset == 0 && h.r.badOrder == 0, "round %d: every message inside its block, in order", round);
    }
    std::printf ("stuck-note fuzz: 300 sessions, %lld keys, %lld note messages, %lld left on\n", events, notes, left);
}

// ------------------------------------------------------------------------------------------------ 8. the load

static void testCpu()
{
    using clk = std::chrono::steady_clock;
    // The busiest setting: 1/32 steps, every voice struck on every step, no restart, all CC on, tempo 240, short blocks and two
    // keys in each; then the same with a feedback knob moving all the time (every step worked out again from bar 1).
    double worst = 0.0;
    const char* names[] = { "defaults, 256-sample blocks", "busiest settings, 64-sample blocks", "a knob automated all the time, no restart, up to bar 240" };
    for (int kind = 0; kind < 3; ++kind)
    {
        Host h;
        if (kind > 0) { h.s.step = step32; h.s.plays = playsEveryStep; h.s.order = orderClassic; h.s.restart = restartOff; h.bpm = 240.0; h.s.source = sourceLfoAndKeys; h.s.range = 6; h.s.scale = 12; for (auto& o : h.s.ccOn) o = true; }
        const std::vector<InputEvent> ev { { 0, InputEvent::noteOn, 0, 60 }, { 20, InputEvent::noteOff, 0, 60 } };
        const int n = kind > 0 ? 64 : 256;
        const double seconds = kind == 2 ? 60.0 : 120.0;
        if (kind == 2) h.s.source = sourceLfo;
        const auto t0 = clk::now();
        for (long long i = 0; i < (long long) (seconds * h.sr / n); ++i) { if (kind == 2) h.s.linear = (int) (i % 101); h.block (n, kind == 1 ? ev : std::vector<InputEvent> {}); if (h.r.all.size() > 50000) h.r.all.clear(); }
        const double load = 100.0 * std::chrono::duration<double> (clk::now() - t0).count() / seconds;
        std::printf ("CPU: %s: %.4f %% of one core\n", names[kind], load);
        worst = std::max (worst, load);
    }
    CHECK (worst < 0.5, "the engine stays under 0.5 %% of one core (%.4f)", worst);
    // Starting far into a song without restarts: the whole way is worked out at once.
    Host h; h.s.step = step32; h.s.restart = restartOff; h.ppq = 4.0 * 2000.0 + 0.3;
    const auto t0 = clk::now(); h.block (128);
    const double ms = 1000.0 * std::chrono::duration<double> (clk::now() - t0).count();
    std::printf ("CPU: starting at bar 2001 without restarts, 1/32 steps: %.3f ms once\n", ms);
    CHECK (ms < 6.0, "starting at bar 2001 takes %.3f ms", ms);
}

int main()
{
    testLoop();
    testFingerprint();
    testSamePlace();
    testCycleAndJumps();
    testTempoAndBars();
    testNotes();
    testKeys();
    testPassing();
    testPresets();
    testValues();
    testFuzz();
    testCpu();
    if (failures == 0) std::printf ("engine tests: %lld checks passed\n", checks);
    else               std::printf ("engine tests: %lld of %lld checks FAILED\n", failures, checks);
    return failures == 0 ? 0 : 1;
}
