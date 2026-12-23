// See include/quids/Engine.h.

#include "quids/Engine.h"
#include "quids/Scales.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace quids
{
    namespace
    {
        constexpr double kTicks = (double) kTicksPerQuarter;

        Tick floorDiv (Tick a, Tick b)
        {
            const Tick q = a / b;
            return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
        }
        Tick ceilDiv (Tick a, Tick b) { return -floorDiv (-a, b); }
        int between (int lo, int v, int hi) { return std::max (lo, std::min (hi, v)); }
    }

    // ------------------------------------------------------------------------------------------------ the menus

    Tick stepTicks (int step, Tick bar)
    {
        constexpr Tick q = kTicksPerQuarter;
        switch (step)
        {
            case step4Bars: return bar * 4;
            case step2Bars: return bar * 2;
            case stepBar:   return bar;
            case step2:     return q * 2;
            case step2T:    return q * 4 / 3;
            case step4:     return q;
            case step4T:    return q * 2 / 3;
            case step8:     return q / 2;
            case step8T:    return q / 3;
            case step16:    return q / 4;
            case step16T:   return q / 6;
            case step32:    return q / 8;
            default:        return q / 2;
        }
    }
    Tick restartTicks (int restart, Tick bar)
    {
        return restart <= restartOff || restart >= kNumRestarts ? 0 : bar * ((Tick) 1 << (restart - restart1));
    }
    Tick rateTicks (int rate, Tick bar)
    {
        static constexpr int bars[kNumRates] = { 0, 0, 1, 2, 3, 4, 5, 6, 8, 12, 16, 32 };
        if (rate == rate4) return kTicksPerQuarter;
        if (rate == rate2) return kTicksPerQuarter * 2;
        return bar * bars[between (rateBar, rate, kNumRates - 1)];
    }

    // ------------------------------------------------------------------------------------------------ volts and notes

    unsigned allowedNotes (int scaleIndex, int notes)
    {
        const auto& s = scales::kScales[between (0, scaleIndex, scales::kNumScales - 1)];
        unsigned all = 0;
        for (int i = 0; i < s.count; ++i) all |= 1u << s.notes[(std::size_t) i];
        if (notes != notesTriad && notes != notesSeventh) return all;
        unsigned chord = 1u;
        const bool seventh = notes == notesSeventh;
        if (s.count == 7)
        {
            chord |= 1u << s.notes[2] | 1u << s.notes[4];
            if (seventh) chord |= 1u << s.notes[6];
            return chord;
        }
        auto nearest = [&] (std::initializer_list<int> wish) { for (int n : wish) if ((all >> n) & 1u) { chord |= 1u << n; return; } };
        nearest ({ 4, 3, 5, 2 });
        nearest ({ 7, 6, 8 });
        if (seventh) nearest ({ 10, 11, 9, 8 });
        return chord;
    }

    int noteFor (Volt v, const Settings& s)
    {
        const int low = between (0, s.lowest, 115), span = 12 * between (1, s.range, 6);
        const Volt place = (limit (v, kLimit) + kLimit) * span / 20;                        // semitones above the lowest note, 1 = 2^30
        const unsigned allowed = allowedNotes (s.scale, s.notes);
        int best = low;
        Volt away = INT64_MAX;
        for (int i = 0; i <= span && low + i <= 127; ++i)
        {
            if (((allowed >> ((low + i - s.key + 120) % 12)) & 1u) == 0) continue;
            const Volt d = place > i * kVolt ? place - i * kVolt : i * kVolt - place;
            if (d < away) { away = d; best = low + i; }
        }
        return best;
    }

    int voicePitch (Volt v, int voice, const Settings& s)
    {
        int p = noteFor (v, s) + 12 * between (-3, s.octave[voice], 3);
        while (p > 127) p -= 12;
        while (p < 0) p += 12;
        return p;
    }

    Volt keyVolts (int note, const Settings& s)
    {
        const int low = between (0, s.lowest, 115), span = 12 * between (1, s.range, 6);
        return limit ((Volt) (note - low) * 20 * kVolt / span - kLimit, kLimit);
    }

    Volt lfoVolts (const Settings& s, std::int64_t num, std::int64_t den)
    {
        return shapeAt (s.shape, num, den) * 5 * between (0, s.level, 100) / 100 + (Volt) s.offset * kVolt / 10;
    }

    // ------------------------------------------------------------------------------------------------ the place in the song

    Engine::Plan Engine::planFor (const Settings& s, Tick bar)
    {
        Plan p;
        p.c = { stepTicks (s.step, bar), restartTicks (s.restart, bar), bar };
        p.rate = rateTicks (s.rate, bar);
        p.order = s.order; p.source = s.source; p.shape = s.shape;
        p.level = between (0, s.level, 100); p.offset = between (-50, s.offset, 50);
        p.linear = between (0, s.linear, 100); p.nonlinear = between (0, s.nonlinear, 100);
        p.lowest = s.lowest; p.range = s.range;
        return p;
    }

    Settings Engine::keyMap (const Plan& p)
    {
        Settings s;
        s.lowest = p.lowest; s.range = p.range;
        return s;
    }

    Engine::Stretch Engine::stretchAt (const Clock& c, Tick t)
    {
        if (c.restart > 0) return { floorDiv (t, c.restart) * c.restart, c.restart };
        if (t >= 0) return { 0, 0 };
        const Tick before = c.bar * 32;                       // before bar 1 (a count-in): stretches of 32 bars
        return { floorDiv (t, before) * before, before };
    }

    Tick Engine::nextStep (const Clock& c, Tick from)
    {
        const Stretch st = stretchAt (c, from);
        const Tick b = st.start + ceilDiv (from - st.start, c.step) * c.step;
        return st.length > 0 ? std::min (b, st.start + st.length) : b;
    }

    // What the source gives at step n, a turn of stage 1.
    Engine::Entry Engine::enter (const Plan& p, Tick stretch, Tick n, int& keyPlace, bool withKeys) const
    {
        const int turn = p.order == orderClassic ? 1 : kStages;
        Entry e;
        e.cycle = 2 * p.rate;
        e.place = (2 * n + turn) * p.c.step % e.cycle;
        e.count = n / turn;
        e.input = (Volt) p.offset * kVolt / 10;
        if (p.source == sourceLfo || p.source == sourceLfoAndKeys) e.input += shapeAt (p.shape, e.place, e.cycle) * 5 * p.level / 100;
        else if (p.source == sourceRandom) e.input += randomAt (e.count) * 5 * p.level / 100;
        if (! p.hasKeys()) return e;
        const Tick now = stretch + n * p.c.step;
        while (withKeys && keyPlace < keyCount && keys[(std::size_t) keyPlace].at <= now) ++keyPlace;
        if (withKeys && keyPlace > 0 && keys[(std::size_t) keyPlace - 1].at >= stretch)
        {
            e.key = keyVolts (keys[(std::size_t) keyPlace - 1].note, keyMap (p));
            e.input += e.key;
        }
        else if (p.source == sourceKeys) e.enters = false;
        return e;
    }

    Engine::Entry Engine::lastEntry() const
    {
        int place = 0;
        return enter (plan, curStretch, plan.order == orderClassic ? curN : curN - curN % kStages, place, true);
    }

    // One step: what comes from the source, if stage 1 takes a value now, and the stages moved on.
    void Engine::advance (Stages& st, const Plan& p, Tick stretch, Tick n, int& keyPlace, bool withKeys) const
    {
        const bool classic = p.order == orderClassic;
        Entry e;
        if (classic || n % kStages == 0) e = enter (p, stretch, n, keyPlace, withKeys);
        st.step (n, classic, e.enters, e.input, p.linear, p.nonlinear);
    }

    Stages Engine::workOut (const Plan& p, Tick stretch, Tick n, bool withKeys) const
    {
        Stages st;
        int place = 0;
        for (Tick i = 0; i <= n; ++i) advance (st, p, stretch, i, place, withKeys);
        return st;
    }

    Stages Engine::stagesAt (const Settings& s, Tick bar, Tick at) const
    {
        const Plan p = planFor (s, bar);
        const Stretch st = stretchAt (p.c, at);
        return workOut (p, st.start, floorDiv (at - st.start, p.c.step), false);
    }

    // ------------------------------------------------------------------------------------------------ notes

    int Engine::offsetOf (double q, const Segment& g)
    {
        const double o = (double) g.offset + (q - g.from) / g.qps;
        if (! (o > (double) g.offset)) return std::min (g.offset, g.last);
        if (o >= (double) g.last) return g.last;
        return std::min (g.last, (int) std::lround (o));
    }

    void Engine::startVoice (int voice, int pitch, int offset, double off, const Settings& s, Sink& out)
    {
        endNote (voice, offset, out);
        auto& v = voices[(std::size_t) voice];
        const int channel = between (1, s.channel[voice], 16);
        auto& count = voiceCount[channel][pitch];
        if (count > 0) out.note (offset, channel, pitch, 0);          // two voices on one note: strike it again
        ++count;
        v = { true, channel, pitch, off };
        out.note (offset, channel, pitch, between (1, s.velocity[voice], 127));
    }

    void Engine::endNote (int voice, int offset, Sink& out)
    {
        auto& v = voices[(std::size_t) voice];
        if (! v.on) return;
        v.on = false;
        auto& count = voiceCount[v.channel][v.pitch];
        if (count > 0) --count;
        // Still wanted by another voice, or by a key passed on and held: its own end will come.
        if (count == 0 && ! passedOn[v.channel - 1][v.pitch]) out.note (offset, v.channel, v.pitch, 0);
    }

    void Engine::endAll (int offset, Sink& out)
    {
        for (int i = 0; i < kVoices; ++i) endNote (i, offset, out);
    }

    // The stages as they are now become notes. turned: the voices whose stage just moved (or, after a jump, all of them).
    void Engine::playVoices (const Settings& s, int offset, double q, unsigned turned, Sink& out)
    {
        const bool changes = s.plays != playsOnTurn && s.plays != playsEveryStep;
        const unsigned play = s.plays == playsEveryStep ? 0xFu : turned;
        int pitch[kVoices];
        bool strike[kVoices];
        for (int i = 0; i < kVoices; ++i)
        {
            strike[i] = false;
            pitch[i] = 0;
            if (((play >> i) & 1u) == 0) continue;
            const auto& v = voices[(std::size_t) i];
            const bool want = s.on[i] && state.filled[i];
            if (want) pitch[i] = voicePitch (state.v[i], i, s);
            const bool same = want && changes && v.on && v.off < 0.0 && v.pitch == pitch[i] && v.channel == between (1, s.channel[i], 16);
            if (same) continue;
            strike[i] = want;
            endNote (i, offset, out);
        }
        const Tick length = plan.c.step * (s.plays == playsOnTurn && plan.order != orderClassic ? kStages : 1);
        const double off = changes ? -1.0 : q + (double) length * between (1, s.lengthPercent, 100) / 100.0 / kTicks;
        for (int i = 0; i < kVoices; ++i) if (strike[i]) startVoice (i, pitch[i], offset, off, s, out);
        considerValues (offset);
    }

    // ------------------------------------------------------------------------------------------------ keys

    // A key as close to a step's line as the host's rounding belongs to that step.
    Tick Engine::keyTick (double q) const
    {
        const double t = q * kTicks;
        const Tick line = nextStep (plan.c, (Tick) std::ceil (t - kSettle));
        return (double) line <= t + kSettle ? line : (Tick) std::ceil (t);
    }

    void Engine::addKey (Tick at, int note)
    {
        if (keyCount > 0 && keys[(std::size_t) keyCount - 1].at >= at)                       // the newest of a chord counts
            at = keys[(std::size_t) --keyCount].at;
        if (keyCount == kMaxKeys)
        {
            std::move (keys.begin() + 1, keys.end(), keys.begin());
            --keyCount;
        }
        keyCursor = 0;
        keys[(std::size_t) keyCount++] = { at, (std::uint8_t) note };
    }

    void Engine::hold (int note, bool down)
    {
        const auto end = held.begin() + heldCount;
        const auto it = std::find (held.begin(), end, (std::uint8_t) note);
        if (it != end) { std::move (it + 1, end, it); --heldCount; }
        if (down) held[(std::size_t) heldCount++] = (std::uint8_t) note;
    }

    void Engine::forgetKeys() { keyCount = keyCursor = heldCount = 0; }

    void Engine::keysAtRestart (Tick start)
    {
        int k = 0;
        while (k < keyCount && keys[(std::size_t) k].at < start) ++k;
        std::move (keys.begin() + k, keys.begin() + keyCount, keys.begin());
        keyCount -= k;
        keyCursor = 0;
        if (keyCount == 0 && heldCount > 0) addKey (start, held[(std::size_t) heldCount - 1]);
    }

    void Engine::keysRoundCycle (double loopEnd, double loopStart)
    {
        const Tick end = (Tick) std::llround (loopEnd * kTicks), start = (Tick) std::llround (loopStart * kTicks);
        int n = 0;
        for (int i = 0; i < keyCount; ++i)
        {
            const auto k = keys[(std::size_t) i];
            if (k.at >= end - (Tick) kSettle) keys[(std::size_t) n++] = { std::max (start, k.at - end + start), k.note };
        }
        keyCount = n;
        keyCursor = 0;
        if (keyCount == 0 && heldCount > 0) addKey (start, held[(std::size_t) heldCount - 1]);
    }

    // ------------------------------------------------------------------------------------------------ a step

    void Engine::considerValues (int offset)
    {
        for (int i = 0; i < kStages; ++i)
            if (state.filled[i]) stream.consider (i, absSample + offset, offset, ccValue (state.v[i]), false);
    }

    void Engine::playStep (const Settings& s, Tick at, int offset, Sink& out)
    {
        const Stretch st = stretchAt (plan.c, at);
        const Tick n = (at - st.start) / plan.c.step;
        if (n == 0)                                            // a restart: the stages are empty
        {
            endAll (offset, out);
            keysAtRestart (st.start);
            state.clear();
        }
        else if (! stateValid || st.start != curStretch || n != curN + 1)
        {
            state = workOut (plan, st.start, n - 1, true);
            keyCursor = 0;
        }
        advance (state, plan, st.start, n, keyCursor, true);
        stateValid = true;
        curStretch = st.start;
        curN = n;
        stepShown = at;
        moved = plan.order == orderClassic ? 0xFu : 1u << (n % kStages);
        ++stepCount;
        playVoices (s, offset, heard (at), moved, out);
    }

    // Start, a jump, or the cycle coming round: the stages at this place. With "When the note changes" the notes that would be
    // sounding here start now, unless the next step is about to arrive.
    void Engine::jumpTo (const Settings& s, double q, const Segment& g, Sink& out)
    {
        const double t = q * kTicks - kSettle;
        const Tick next = nextStep (plan.c, (Tick) std::ceil (t - kStartTicks));
        lastTick = next - 1;
        stateValid = false;
        if ((double) next <= t + kStartTicks) return;                 // on a step: it plays by itself

        const Tick here = std::min ((Tick) std::floor (t), next - 1);
        const Stretch st = stretchAt (plan.c, here);
        const Tick n = (here - st.start) / plan.c.step;
        state = workOut (plan, st.start, n, true);
        keyCursor = 0;
        stateValid = true;
        curStretch = st.start;
        curN = n;
        stepShown = st.start + n * plan.c.step;
        moved = plan.order == orderClassic ? 0xFu : 1u << (n % kStages);
        ++stepCount;
        const bool room = (double) next - t >= (double) kChaseRoom;
        if (room && s.plays != playsOnTurn && s.plays != playsEveryStep) playVoices (s, offsetOf (q, g), q, 0xFu, out);
        else considerValues (offsetOf (q, g));
    }

    // ------------------------------------------------------------------------------------------------ incoming messages

    // useKeys: the source takes the keys, so they are not heard themselves.
    void Engine::takeEvent (const InputEvent& e, int index, double q, bool useKeys, bool running, Sink& out)
    {
        const int ch = e.channel & 15, note = e.note & 127;
        switch (e.type)
        {
            case InputEvent::noteOn:
                if (useKeys)
                {
                    hold (note, true);
                    if (running) addKey (keyTick (q), note);
                    return;
                }
                passedOn[ch][note] = true;
                break;
            case InputEvent::noteOff:
                hold (note, false);
                if (! passedOn[ch][note] && useKeys) return;
                passedOn[ch][note] = false;                                   // its note-on went on, so does this,
                if (voiceCount[ch + 1][note] > 0) return;                     // unless a voice plays the same note: that one ends it
                break;
            case InputEvent::allNotesOff:
                endAll (e.offset, out);                                       // they sound again at each voice's next note
                forgetKeys();
                stateValid = false;
                for (auto& p : passedOn[ch]) p = false;
                break;
            case InputEvent::other: break;
        }
        out.pass (index);
    }

    // ------------------------------------------------------------------------------------------------ a stretch of a block

    void Engine::render (const Settings& s, const Segment& g, const InputEvent* events, int numEvents, int upTo, Sink& out)
    {
        constexpr double kNever = 1.0e300, kSame = 1.0e-9;
        for (int guard = 0; guard < 100000; ++guard)
        {
            const Tick next = nextStep (plan.c, std::max (lastTick + 1, (Tick) std::ceil ((g.from - kJumpTolerance) * kTicks - kSettle)));
            const double stepAt = heard (next) < g.to - kSame ? heard (next) : kNever;

            int ending = -1;
            double endAt = kNever;
            for (int i = 0; i < kVoices; ++i)
            {
                const auto& v = voices[(std::size_t) i];
                if (v.on && v.off >= 0.0 && v.off < g.to - kSame && v.off < endAt) { ending = i; endAt = v.off; }
            }
            const double first = std::min (stepAt, endAt);
            const int firstOffset = first < kNever ? offsetOf (std::max (first, g.from), g) : INT_MAX;

            if (eventIndex < numEvents && events[eventIndex].offset < upTo && events[eventIndex].offset <= firstOffset)
            {
                const auto& e = events[eventIndex];
                takeEvent (e, eventIndex, g.from + (e.offset - g.offset) * g.qps, s.usesKeys(), true, out);
                ++eventIndex;
            }
            else if (first >= kNever) break;
            else if (endAt <= first + kSame) endNote (ending, firstOffset, out);
            else
            {
                playStep (s, next, firstOffset, out);
                lastTick = next;
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ a block

    Engine::Engine()
    {
        for (int i = 0; i < kStages; ++i)
        {
            ccNumber[i] = kDefaultCc + i;
            stream.setLane (i, ccNumber[i], ccNumber[i] + 32);
        }
        stream.prepare (sampleRateNow);
    }

    void Engine::prepare (double sampleRate)
    {
        sampleRateNow = sampleRate > 0.0 ? sampleRate : 48000.0;
        stream.prepare (sampleRateNow);
        resetPending = true;
    }

    void Engine::bypass (const InputEvent* events, int numEvents, Sink& out)
    {
        endAll (0, out);
        forgetKeys();
        isRunning = false;
        resetPending = false;
        overshoot = -1.0;
        for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, false, false, out);
        forgetKeys();
    }

    void Engine::process (const Settings& s, const Block& b, const InputEvent* events, int numEvents, Sink& out)
    {
        eventIndex = 0;
        if (b.numSamples <= 0)                                 // no room for a step; messages still go through
        {
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, expected, s.usesKeys(), isRunning, out);
            return;
        }

        // Switches that act at once
        for (int i = 0; i < kVoices; ++i) if (! s.on[i]) endNote (i, 0, out);
        const int wantChannel = between (1, s.ccChannel, 16);
        if (wantChannel != ccChannel)
        {
            stream.moveChannel (ccChannel, 0, out);
            ccChannel = wantChannel;
        }
        for (int i = 0; i < kStages; ++i)
        {
            const int number = between (0, s.cc[i], 31);
            if (number != ccNumber[i]) stream.moveLane (i, number, number + 32, ccChannel, 0, out);
            ccNumber[i] = number;
            stream.setEnabled (i, s.ccOn[i], absSample, 0);
        }

        const bool run = b.playing && b.havePosition && b.sampleRate > 0.0 && std::isfinite (b.ppq) && std::fabs (b.ppq) < 1.0e6;
        if (resetPending || (! run && isRunning))
        {
            endAll (0, out);
            forgetKeys();
            isRunning = false;
            resetPending = false;
        }
        if (! run)
        {
            overshoot = -1.0;
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, s.usesKeys(), false, out);
            stream.flush (ccChannel, out);
            absSample += b.numSamples;
            return;
        }

        const int unit = between (1, b.beatUnit, 64), beats = between (1, b.beats, 99);
        const Tick bar = std::max ((Tick) 75, (Tick) kTicksPerQuarter * 4 * beats / unit);
        const Plan now = planFor (s, bar);
        if (! (now == plan))                                   // the next step is worked out afresh from the last restart
        {
            plan = now;
            stateValid = false;
        }

        const double bpm = std::isfinite (b.bpm) && b.bpm > 0.0 ? std::min (b.bpm, 2000.0) : 120.0;
        const double qps = bpm / 60.0 / b.sampleRate;
        const int last = b.numSamples - 1;
        const bool loop = b.looping && std::isfinite (b.loopStart) && std::isfinite (b.loopEnd) && b.loopEnd > b.loopStart + kJumpTolerance;
        Segment g { b.ppq, b.ppq + b.numSamples * qps, qps, 0, last };

        if (! isRunning)
        {
            isRunning = true;
            stream.flush (ccChannel, out);                     // an output just switched off still sends its 0
            stream.forget();                                   // every value is sent afresh
            const int newest = heldCount > 0 ? held[(std::size_t) heldCount - 1] : -1;
            keyCount = keyCursor = 0;
            if (newest >= 0) addKey ((Tick) std::floor (b.ppq * kTicks), newest);      // a key held while Play is pressed counts
            jumpTo (s, b.ppq, g, out);
        }
        else if (std::fabs (b.ppq - expected) > kJumpTolerance + std::fabs (qps - previousQps) * previousSamples)
        {
            const bool cameRound = loop && std::fabs (b.ppq - b.loopStart) <= kJumpTolerance && expected >= b.loopEnd - kJumpTolerance;
            const bool alreadyRound = loop && overshoot >= 0.0 && b.ppq >= b.loopStart - kJumpTolerance
                                      && b.ppq <= b.loopStart + overshoot + kJumpTolerance;
            if (! alreadyRound)                                // else: the last block already played past the cycle end
            {
                endAll (0, out);
                if (cameRound) keysRoundCycle (b.loopEnd, b.loopStart);      // a key held while the cycle comes round is still held
                else forgetKeys();
                jumpTo (s, cameRound ? std::min (b.ppq, b.loopStart) : b.ppq, g, out);
            }
        }
        previousQps = qps;
        previousSamples = b.numSamples;
        if (stateValid) considerValues (0);                    // whatever could not be sent yet; not before the first step

        // A block that runs over the cycle end continues from the cycle start (several times for a tiny cycle).
        bool wrapped = false;
        for (int turns = 0; loop && turns < 64 && g.from < b.loopEnd - 1.0e-9 && g.to > b.loopEnd + 1.0e-9; ++turns)
        {
            const double over = g.to - b.loopEnd;
            const int at = offsetOf (b.loopEnd, g);
            Segment before = g;
            before.to = b.loopEnd;
            render (s, before, events, numEvents, at, out);
            endAll (at, out);
            keysRoundCycle (b.loopEnd, b.loopStart);
            g = { b.loopStart, b.loopStart + over, qps, at, last };
            jumpTo (s, b.loopStart, g, out);
            wrapped = true;
        }
        render (s, g, events, numEvents, INT_MAX, out);
        expected = g.to;
        overshoot = wrapped ? g.to - b.loopStart : -1.0;
        stream.flush (ccChannel, out);
        absSample += b.numSamples;
    }
}
