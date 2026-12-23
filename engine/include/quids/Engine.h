// The Quids Axonanon engine: the host's song position and incoming MIDI in; notes and CC out. Plain C++17, no JUCE, no memory
// allocation while it runs. The stages and the loop are in Loop.h; the handling of the song position, the notes and the CC is
// adapted from 8-Bit Cyfucked 0.2.0.
//
// Rules (also in the README):
//   - Time is counted in ticks, 4800 to a quarter note, from bar 1. Every step length is a whole number of ticks.
//   - The song is cut into stretches by Restart. A stretch begins with empty stages, the LFO and Random at their beginning. The
//     stages at any place are worked out from the start of its stretch with the settings of now: any start, jump, cycle or changed
//     setting lands on the same notes.
//   - A key's value counts from the next step until the next key. At a restart it is forgotten, unless the key is still held.
//   - A key at the same place as a step counts for it. The host may round a key a sample to either side of the step, so every
//     step comes kSettle ticks (half a millisecond at 120 bpm) after its line, and a key that close to a line belongs to it.
//   - The LFO is looked at half way through the time a value stays in stage 1.
//   - Every note-on is remembered with its channel and pitch and ended from that record, so changing a control can never
//     leave a note on.

#pragma once

#include "quids/CcStream.h"
#include "quids/Loop.h"

#include <array>
#include <cstdint>

namespace quids
{
    using Tick = std::int64_t;
    inline constexpr int kTicksPerQuarter = 4800;
    inline constexpr int kVoices = kStages;

    // ---- the menus -------------------------------------------------------------------------------------------------
    enum Step { step4Bars, step2Bars, stepBar, step2, step2T, step4, step4T, step8, step8T, step16, step16T, step32, kNumSteps };
    enum Restart { restartOff, restart1, restart2, restart4, restart8, restart16, restart32, kNumRestarts };
    enum Order { orderModule, orderClassic };
    enum Source { sourceLfo, sourceKeys, sourceLfoAndKeys, sourceRandom, kNumSources };
    enum Rate { rate4, rate2, rateBar, rate2Bars, rate3Bars, rate4Bars, rate5Bars, rate6Bars, rate8Bars, rate12Bars, rate16Bars, rate32Bars, kNumRates };
    enum NoteChoice { notesScale, notesTriad, notesSeventh, kNumNoteChoices };
    enum Plays { playsOnChange, playsOnTurn, playsEveryStep, kNumPlays };

    Tick stepTicks (int step, Tick barTicks);
    Tick restartTicks (int restart, Tick barTicks);      // 0 = Off
    Tick rateTicks (int rate, Tick barTicks);

    // ---- fixed MIDI numbers ------------------------------------------------------------------------------------------
    inline constexpr int kDefaultCcChannel = 9;          // no other particledots plugin uses channel 9
    inline constexpr int kDefaultCc = 20;                // stage 1; the others follow. The fine part is 32 higher.

    struct Settings
    {
        int step = step8, restart = restart8, order = orderModule;
        int source = sourceLfo, shape = shapeSine, rate = rate4Bars;
        int level = 80;                                  // %; 100 % = 5 V up and down (LFO, Random)
        int offset = 15;                                 // tenths of a volt, -50..50
        int linear = 80, nonlinear = 40;                 // %
        int scale = 5, key = 0;                          // Aeolian on C
        int notes = notesScale, lowest = 36, range = 4;  // C1; octaves
        bool on[kVoices] = { true, true, true, true };
        int octave[kVoices] = { 0, 1, -1, 0 };
        int velocity[kVoices] = { 96, 96, 96, 96 };
        int channel[kVoices] = { 1, 2, 3, 4 };
        int plays = playsOnChange, lengthPercent = 80;
        bool ccOn[kStages] = { false, false, false, false };
        int cc[kStages] = { kDefaultCc, kDefaultCc + 1, kDefaultCc + 2, kDefaultCc + 3 };
        int ccChannel = kDefaultCcChannel;

        bool usesKeys() const { return source == sourceKeys || source == sourceLfoAndKeys; }
        bool usesLfo() const { return source == sourceLfo || source == sourceLfoAndKeys; }
    };

    // The semitones above the Key the voices may play, one bit each. Chord notes: of a seven-note scale its 1st, 3rd, 5th (and
    // 7th) note; of any other scale the root and its nearest things to a third, a fifth (and a seventh).
    unsigned allowedNotes (int scale, int notes);
    // The note for a voltage: 0 V is the middle of Range, -10 V and +10 V its ends; then the nearest allowed note (halfway: the lower).
    int noteFor (Volt, const Settings&);
    int voicePitch (Volt, int voice, const Settings&);   // that note, moved by the voice's octave
    Volt keyVolts (int note, const Settings&);           // the other way round: the voltage that comes out as this note
    inline int ccValue (Volt v) { return (int) (((v + kLimit) * 16383 + kLimit) / (2 * kLimit)); }                       // 0..16383
    Volt lfoVolts (const Settings&, std::int64_t num, std::int64_t den);                                          // Level and Offset included

    // What the host says at the start of an audio block.
    struct Block
    {
        bool playing = false, havePosition = false, looping = false;
        double ppq = 0.0;                                // quarter notes; bar 1 beat 1 = 0
        double bpm = 120.0, sampleRate = 48000.0;
        double loopStart = 0.0, loopEnd = 0.0;
        int beats = 4, beatUnit = 4;                     // the time signature
        int numSamples = 0;
    };

    // One incoming MIDI message, in time order. Everything that is not a note is "other".
    struct InputEvent
    {
        enum Type : std::uint8_t { noteOn, noteOff, allNotesOff, other };
        int offset = 0;
        Type type = other;
        std::uint8_t channel = 0;                        // 0..15
        std::uint8_t note = 0;
    };

    // Everything that goes out. Notes and passed messages come in time order, the CC after them (each has its own offset).
    struct Sink : MidiSink
    {
        virtual void pass (int eventIndex) = 0;          // the incoming message goes on unchanged
    };

    inline constexpr double kJumpTolerance  = 0.02;      // quarter notes: a bigger surprise in the position is a jump
    inline constexpr double kStartTicks     = 9.6;       // a step this far behind the start position still plays
    inline constexpr double kSettle         = 5.0;       // ticks; see the rules above
    inline constexpr Tick   kChaseRoom      = 48;        // starting this close before a step: wait for it

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate);                // the next block ends every note and starts afresh

        void process (const Settings&, const Block&, const InputEvent* events, int numEvents, Sink&);
        // Bypassed: ends every note; messages pass untouched. Afterwards it starts afresh from the song position.
        void bypass (const InputEvent* events, int numEvents, Sink&);
        void requestReset() { resetPending = true; }

        // For the panel and the tests.
        bool running() const { return isRunning; }
        const Stages& stages() const { return state; }
        unsigned movedLast() const { return moved; }     // the stages the last step moved
        bool isSounding (int voice) const { return voices[(std::size_t) voice].on; }
        int soundingPitch (int voice) const { return voices[(std::size_t) voice].on ? voices[(std::size_t) voice].pitch : -1; }
        Tick lastStepTick() const { return stepShown; }
        Tick stretchStart() const { return curStretch; }
        Tick stepInStretch() const { return curN; }
        unsigned stepsPlayed() const { return stepCount; }
        const CcStream& ccStream() const { return stream; }
        struct Entry { bool enters = true; Volt input = 0, key = 0; Tick place = 0, cycle = 1, count = 0; };       // place in the LFO's cycle; count: which new value
        Entry lastEntry() const;                         // what stage 1 took at its last turn

        // The stages at a place, worked out from the start of its stretch, with no keys (also used by the tests).
        Stages stagesAt (const Settings&, Tick barTicks, Tick at) const;

    private:
        struct Stretch { Tick start, length; };          // length 0 = no end
        struct Clock { Tick step = 1, restart = 0, bar = 19200; };
        struct Plan                                      // everything the stages depend on; a change works them out again
        {
            Clock c;
            Tick rate = 19200;
            int order = 0, source = 0, shape = 0, level = 0, offset = 0, linear = 0, nonlinear = 0, lowest = 0, range = 1;
            bool operator== (const Plan& o) const
            {
                const bool keysSame = (source != sourceKeys && source != sourceLfoAndKeys) || (lowest == o.lowest && range == o.range);
                return c.step == o.c.step && c.restart == o.c.restart && c.bar == o.c.bar && rate == o.rate && order == o.order && source == o.source
                    && shape == o.shape && level == o.level && offset == o.offset && linear == o.linear && nonlinear == o.nonlinear && keysSame;
            }
            bool hasKeys() const { return source == sourceKeys || source == sourceLfoAndKeys; }
        };
        struct Voice { bool on = false; int channel = 1, pitch = 0; double off = -1.0; };      // off < 0: until its next note
        struct Segment { double from, to, qps; int offset, last; };
        struct KeyAt { Tick at; std::uint8_t note; };                                          // a key's value, from this tick on

        static Plan planFor (const Settings&, Tick bar);
        static Settings keyMap (const Plan&);
        static Stretch stretchAt (const Clock&, Tick t);
        static Tick nextStep (const Clock&, Tick from);                                        // the first step at or after
        static double heard (Tick at) { return ((double) at + kSettle) / (double) kTicksPerQuarter; }
        Entry enter (const Plan&, Tick stretch, Tick n, int& keyPlace, bool withKeys) const;   // what the source gives at step n
        void advance (Stages&, const Plan&, Tick stretch, Tick n, int& keyPlace, bool withKeys) const;
        Stages workOut (const Plan&, Tick stretch, Tick n, bool withKeys) const;               // step n of a stretch

        static int offsetOf (double q, const Segment&);
        void startVoice (int voice, int pitch, int offset, double off, const Settings&, Sink&);
        void endNote (int voice, int offset, Sink&);
        void endAll (int offset, Sink&);
        void playVoices (const Settings&, int offset, double q, unsigned turned, Sink&);
        void playStep (const Settings&, Tick at, int offset, Sink&);
        void jumpTo (const Settings&, double q, const Segment&, Sink&);
        void render (const Settings&, const Segment&, const InputEvent*, int numEvents, int upTo, Sink&);
        void takeEvent (const InputEvent&, int index, double q, bool useKeys, bool running, Sink&);
        void considerValues (int offset);

        Tick keyTick (double q) const;                   // the tick from which a key played at q counts
        void addKey (Tick at, int note);
        void hold (int note, bool down);
        void forgetKeys();                               // everything: stop, a jump, All Notes Off
        void keysAtRestart (Tick start);                 // only what is played from here on, or still held
        void keysRoundCycle (double loopEnd, double loopStart); // keys of the cycle's first step, or still held

        CcStream stream;

        // the stages
        Stages state;
        Plan plan;
        bool stateValid = false;
        Tick curStretch = 0, curN = 0, lastTick = 0, stepShown = 0;
        unsigned moved = 0, stepCount = 0;

        // notes
        std::array<Voice, kVoices> voices {};
        std::uint8_t voiceCount[17][128] {};             // our notes on, per channel (1..16) and pitch
        bool passedOn[16][128] {};                       // keys passed on and still down

        // keys
        static constexpr int kMaxKeys = 4096;
        std::array<KeyAt, kMaxKeys> keys {};             // of this stretch, in time order
        int keyCount = 0, keyCursor = 0;
        std::array<std::uint8_t, 128> held {};           // held now, the newest last
        int heldCount = 0;

        // the position
        bool isRunning = false, resetPending = true;
        double expected = 0.0, overshoot = -1.0, previousQps = 0.0;
        int previousSamples = 0, eventIndex = 0;
        long long absSample = 0;
        double sampleRateNow = 48000.0;
        int ccChannel = kDefaultCcChannel, ccNumber[kStages] = {};
    };
}
