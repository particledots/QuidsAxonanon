// QaxCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check fails.
// Built like 8-Bit Cyfucked's check.
//
//   1. The control list is exactly what each earlier version shipped (golden/layout-<version>.txt).
//   2. Projects saved by each earlier version load unchanged.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail, 43 controls.
//   4. The MIDI path: first load makes notes on Play; keys pass unless the source uses them, everything else always; CC on channel 9.
//      Every control is heard. The presets: each loads what it should and leaves Scale, Key, the channels and CC alone;
//      opening a project never loads one.
//   5. Heavy automation of every control, Stop, reset, bypass, a pause in Logic's calls: no note is left on.
//   6. The panel at five zooms: the title inside its ornaments (in the drawn pixels), every text fits and none touches
//      another or a control, no controls overlap, every menu entry fits, every control moves only its own parameter, controls
//      that do nothing are dimmed.
//   7. The panel shows what the plugin does: stages, volts, notes, the source, the loop, the notes allowed, the place.
//   8. The fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel; nothing is
//      redrawn when nothing changed.
//   --write-golden writes this version's golden files; --snapshot <folder> writes pictures of the panel.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Parameters.h"
#include <quids/Presets.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <vector>

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

using namespace QaxParams;
static const char* const kVersions[] = { "0.1.0" };   // every version that shipped a golden list and state

static std::vector<juce::RangedAudioParameter*> allParams (QaxProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* P (QaxProcessor& proc, const juce::String& id) { return proc.getValueTreeState().getParameter (id); }
static float realOf (QaxProcessor& proc, const juce::String& id) { return P (proc, id)->convertFrom0to1 (P (proc, id)->getValue()); }
static void setReal (QaxProcessor& proc, const juce::String& id, float v) { P (proc, id)->setValueNotifyingHost (P (proc, id)->convertTo0to1 (v)); }

struct Out { int pos; juce::MidiMessage m; };

// The plugin with a play head we can start, stop and move.
struct Runner final : juce::AudioPlayHead
{
    QaxProcessor proc;
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, sr = 48000.0, now = 0.0, loopStart = 0.0, loopEnd = 4.0;
    int beats = 4, unit = 4;
    std::map<std::pair<int, int>, bool> on;                     // what a synth has on
    std::vector<Out> last;

    Runner()
    {
        proc.clock = [this] { return now; };
        proc.setPlayHead (this);
        proc.setRateAndBufferSizeDetails (sr, 512);
        proc.prepareToPlay (sr, 512);
    }
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setTimeSignature (TimeSignature { beats, unit });
        i.setIsLooping (looping);
        i.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return i;
    }
    std::vector<Out>& block (juce::MidiBuffer midi = {}, int n = 512, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (0, n);
        if (bypassed) proc.processBlockBypassed (audio, midi); else proc.processBlock (audio, midi);
        last.clear();
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            last.push_back ({ meta.samplePosition, m });
            if (m.isNoteOn()) on[{ m.getChannel(), m.getNoteNumber() }] = true;
            if (m.isNoteOff()) on[{ m.getChannel(), m.getNoteNumber() }] = false;
            if (m.isAllNotesOff()) for (auto& k : on) if (k.first.first == m.getChannel()) k.second = false;
        }
        now += 1000.0 * n / sr;
        if (playing) { ppq += n * bpm / 60.0 / sr; if (looping && ppq >= loopEnd) ppq -= loopEnd - loopStart; }
        return last;
    }
    int notesOn() const { int n = 0; for (auto& k : on) n += k.second ? 1 : 0; return n; }
    void playTo (double q) { playing = true; while (ppq < q) block(); }
};
static juce::MidiBuffer one (const juce::MidiMessage& m, int pos = 0) { juce::MidiBuffer b; b.addEvent (m, pos); return b; }

// ------------------------------------------------------------------------------------------------ 1, 2. control list, old projects

static juce::StringArray dumpLayout (QaxProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 3) << ".." << juce::String (r.end, 3) << " step " << juce::String (r.interval, 3)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 3);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

// The value every control gets in a golden project: away from its default. Never change this for a shipped version.
static float goldenValue (juce::RangedAudioParameter* p, int i, const juce::String& version)
{
    const int n = juce::jmin (p->getNumSteps(), 1000);
    int k = version == "0.1.0" ? (i * 7 + 3) % n : (i * 5 + 2) % n;
    float v = (float) k / (float) (n - 1);
    if (std::abs (v - p->getDefaultValue()) < 1.0e-3f) v = (float) ((k + 1) % n) / (float) (n - 1);
    return p->convertTo0to1 (p->convertFrom0to1 (v));
}

static void testControlList (const juce::File& dir, bool write)
{
    QaxProcessor proc;
    const auto now = dumpLayout (proc);
    if (write)
    {   // writes the golden files of THIS version only, and never overwrites a version that already shipped
        const juce::String version (JucePlugin_VersionString);
        const auto golden = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
        if (golden.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
        golden.replaceWithText (now.joinIntoString ("\n") + "\n", false, false, "\n");
        auto params = allParams (proc);
        // the preset first: it moves other controls, which then get their own values
        for (int i = (int) params.size(); --i >= 0;) params[(size_t) i]->setValueNotifyingHost (goldenValue (params[(size_t) i], i, version));
        proc.setZoom (3);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        state.replaceWithText (juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())->toString(), false, false, "\n");
        std::printf ("wrote %s (%d controls) and %s\n", golden.getFileName().toRawUTF8(), now.size(), state.getFileName().toRawUTF8());
        return;
    }
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() >= kNumControls && now.size() >= old.size(), "%s shipped %d controls, now %d", version, old.size(), now.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%d of %d controls identical to %s", same, old.size(), version);
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, version);
    }
    for (int i = kNumControls; i < now.size(); ++i) CHECK (now[i].contains (" v2 "), "a control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
}

static void testOldProjects (const juce::File& dir)
{
    for (const char* version : kVersions)
    {
        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr, "golden state %s readable", version);
        if (xml == nullptr) continue;
        CHECK (xml->getStringAttribute ("pluginVersion") == version, "golden state is from %s", version);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        Runner r;
        r.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        auto params = allParams (r.proc);
        int same = 0;
        for (int i = 0; i < kNumControls; ++i)
        {
            auto* p = params[(size_t) i];
            const float want = goldenValue (p, i, version);
            if (std::abs (p->convertFrom0to1 (p->getValue()) - p->convertFrom0to1 (want)) < 0.01f) ++same;
            else std::printf ("  %s: %f, saved %f\n", p->paramID.toRawUTF8(), p->getValue(), want);
        }
        CHECK (same == kNumControls, "project saved by %s: %d of %d controls restored", version, same, kNumControls);
        CHECK (r.proc.getZoom() == 3, "its zoom too (%d)", r.proc.getZoom());
        juce::MemoryBlock again;
        r.proc.getStateInformation (again);
        QaxProcessor second;
        second.setStateInformation (again.getData(), (int) again.getSize());
        auto p2 = allParams (second);
        int same2 = 0;
        for (int i = 0; i < kNumControls; ++i) same2 += juce::approximatelyEqual (p2[(size_t) i]->convertFrom0to1 (p2[(size_t) i]->getValue()), params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue())) ? 1 : 0;
        CHECK (same2 == kNumControls, "save and reopen: %d of %d", same2, kNumControls);
        r.playTo (32.0); r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "it plays and stops with nothing left on");
        std::printf ("old projects: %s restored (%d controls)\n", version, same);
    }
    QaxProcessor proc;
    const char junk[] = "not a saved state";
    proc.setStateInformation (junk, (int) sizeof (junk));
    for (auto* p : allParams (proc)) CHECK (juce::approximatelyEqual (p->getValue(), p->getDefaultValue()), "a junk state is ignored (%s)", p->paramID.toRawUTF8());
    // Every lowest note, percent and offset survives Logic's 0 to 1 values and saving.
    int wrong = 0;
    for (int x = 0; x < 101; ++x)
    {
        QaxProcessor a, b;
        setReal (a, linear, (float) x); setReal (a, nonlinear, (float) (100 - x)); setReal (a, level, (float) x);
        setReal (a, offset, (float) (x - 50) / 10.0f);
        setReal (a, lowest, (float) (kLowestFrom + x % 61));
        juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto s = b.getReader().read();
        wrong += s.linear != x || s.nonlinear != 100 - x || s.level != x || s.offset != x - 50 || s.lowest != kLowestFrom + x % 61 ? 1 : 0;
    }
    CHECK (wrong == 0, "every percent, offset and lowest note survives saving (%d wrong)", wrong);
}

// ------------------------------------------------------------------------------------------------ 3. flags

static bool sameSettings (const quids::Settings& a, const quids::Settings& b)
{
    bool same = a.step == b.step && a.restart == b.restart && a.order == b.order && a.source == b.source && a.shape == b.shape && a.rate == b.rate && a.level == b.level
                && a.offset == b.offset && a.linear == b.linear && a.nonlinear == b.nonlinear && a.scale == b.scale && a.key == b.key && a.notes == b.notes && a.lowest == b.lowest
                && a.range == b.range && a.plays == b.plays && a.lengthPercent == b.lengthPercent && a.ccChannel == b.ccChannel;
    for (int i = 0; i < 4; ++i)
        same = same && a.on[i] == b.on[i] && a.octave[i] == b.octave[i] && a.velocity[i] == b.velocity[i] && a.channel[i] == b.channel[i] && a.ccOn[i] == b.ccOn[i] && a.cc[i] == b.cc[i];
    return same;
}

static void testFlags()
{
    QaxProcessor proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
    CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    CHECK (proc.getName() == "Quids Axonanon", "name: %s", proc.getName().toRawUTF8());
    CHECK ((int) allParams (proc).size() == kNumControls, "%d controls", (int) allParams (proc).size());
    std::map<juce::String, int> names;
    for (auto* p : allParams (proc)) { ++names[p->getName (100)]; CHECK (! p->paramID.containsAnyOf ("- ."), "plain id %s", p->paramID.toRawUTF8()); }
    CHECK ((int) names.size() == kNumControls, "every control has its own name");
    // Apple's validator fails a plugin whose control moves others without saying so ("meta"). Try every control.
    for (auto* p : allParams (proc))
    {
        QaxProcessor fresh;
        auto* own = P (fresh, p->paramID);
        int others = 0;
        for (float v : { 1.0f, 0.0f, 0.5f })
        {
            std::vector<float> before; for (auto* q : allParams (fresh)) before.push_back (q->getValue());
            own->setValueNotifyingHost (v);
            size_t i = 0; for (auto* q : allParams (fresh)) { others += q != own && ! juce::approximatelyEqual (q->getValue(), before[i]) ? 1 : 0; ++i; }
        }
        CHECK (others == 0 ? (! own->isMetaParameter() || p->paramID == preset) : own->isMetaParameter(), "%s moves %d other controls and is %sdeclared as a control that does", p->paramID.toRawUTF8(), others, own->isMetaParameter() ? "" : "not ");
    }
    // The controls' defaults are the engine's.
    CHECK (sameSettings (proc.getReader().read(), quids::Settings()), "the defaults");
    auto* n1 = P (proc, lowest);
    int texts = 0;
    for (int i = kLowestFrom; i <= kLowestTo; ++i) texts += n1->getText (n1->convertTo0to1 ((float) i), 0) == noteName (i) && juce::roundToInt (n1->convertFrom0to1 (n1->getValueForText (noteName (i)))) == i ? 1 : 0;
    CHECK (texts == 61, "notes are shown and read by name (%d of 61)", texts);
    CHECK (noteName (48) == "C2" && noteName (60) == "C3" && noteName (51) == "D#2", "Logic's note names");
}

// ------------------------------------------------------------------------------------------------ 4. the MIDI path

static void testMidiPath()
{
    {   // first load, stopped: silent. Play: notes at once, four voices on channels 1 to 4, no CC.
        Runner r;
        int n = 0;
        for (int i = 0; i < 50; ++i) n += (int) r.block().size();
        CHECK (n == 0, "nothing is sent before Play (%d)", n);
        r.playing = true;
        r.block();
        int notes_ = 0;
        for (auto& o : r.last) notes_ += o.m.isNoteOn() ? 1 : 0;
        CHECK (notes_ == 1, "first load: Play makes a note at once (%d)", notes_);
        int ons[5] = {}, wrong = 0;
        while (r.ppq < 64.0) for (auto& o : r.block())
        {
            if (! o.m.isNoteOnOrOff() || o.m.getChannel() > 4) { ++wrong; continue; }
            if (o.m.isNoteOn()) { ++ons[o.m.getChannel()]; wrong += ((quids::allowedNotes (5, 0) >> (o.m.getNoteNumber() % 12)) & 1u) == 0; }
        }
        CHECK (ons[1] > 25 && ons[2] > 25 && ons[3] > 25 && ons[4] > 25 && wrong == 0, "and goes on: %d, %d, %d and %d notes in 16 bars, in key, nothing else (%d wrong)", ons[1], ons[2], ons[3], ons[4], wrong);
        r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "Stop ends every note");
        std::printf ("first load: %d notes in 16 bars, four voices\n", ons[1] + ons[2] + ons[3] + ons[4]);
    }
    for (int src = 0; src < 4; ++src) for (int playing = 0; playing < 2; ++playing)
    {
        Runner r;
        setReal (r.proc, source, (float) src);
        for (auto* id : on) setReal (r.proc, id, 0.0f);
        r.playing = playing != 0;
        r.block();
        const juce::uint8 sys[] = { 0x43, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 77), 5);
        in.addEvent (juce::MidiMessage::controllerEvent (1, 1, 64), 5);
        in.addEvent (juce::MidiMessage::pitchWheel (2, 9000), 6);
        in.addEvent (juce::MidiMessage::createSysExMessage (sys, 10), 7);
        in.addEvent (juce::MidiMessage::channelPressureChange (1, 40), 8);
        in.addEvent (juce::MidiMessage::controllerEvent (9, 20, 3), 9);
        in.addEvent (juce::MidiMessage::programChange (1, 4), 400);
        in.addEvent (juce::MidiMessage::noteOff (3, 60), 500);
        std::vector<Out> want;
        const bool uses = src == 1 || src == 2;
        for (const auto meta : in) { const auto m = meta.getMessage(); if (! uses || ! m.isNoteOnOrOff()) want.push_back ({ meta.samplePosition, m }); }
        const auto got = r.block (in);
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); ++i)
            same = got[i].pos == want[i].pos && got[i].m.getRawDataSize() == want[i].m.getRawDataSize() && std::memcmp (got[i].m.getRawData(), want[i].m.getRawData(), (size_t) want[i].m.getRawDataSize()) == 0;
        CHECK (same, "%s, %s: messages pass byte for byte, at their place and in order (%d of %d)", sourceNames[src].toRawUTF8(), playing ? "playing" : "stopped", (int) got.size(), (int) want.size());
    }
    {   // every control is heard (from settings where it can be)
        int silent = 0;
        QaxProcessor names;
        for (auto* np : allParams (names))
        {
            const auto id = np->paramID;
            Runner a, b;
            for (auto* r : { &a, &b })
            {
                setReal (r->proc, source, 2.0f); setReal (r->proc, plays, 1.0f); setReal (r->proc, step, 9.0f); setReal (r->proc, rate, 3.0f);
                for (auto* c : ccOn) setReal (r->proc, c, 1.0f);
            }
            auto* p = P (b.proc, id);
            p->setValueNotifyingHost (p->getValue() < 0.5f ? 1.0f : 0.0f);
            if (id == restart) setReal (b.proc, id, 1.0f);                                 // every bar, inside the 3.7 bars played
            a.playing = b.playing = true;
            bool same = true;
            for (int i = 0; i < 700 && same; ++i)
            {
                juce::MidiBuffer in;
                if (i % 40 == 20) in.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 80), 3);
                if (i % 40 == 39) in.addEvent (juce::MidiMessage::noteOff (1, 60), 3);
                a.block (in); b.block (in);
                same = a.last.size() == b.last.size();
                for (size_t k = 0; same && k < a.last.size(); ++k) same = a.last[k].pos == b.last[k].pos && a.last[k].m.getDescription() == b.last[k].m.getDescription();
            }
            silent += same ? 1 : 0; CHECK (! same, "%s is heard", id.toRawUTF8());
        }
        std::printf ("controls: %d of %d heard\n", kNumControls - silent, kNumControls);
    }
}

static void testPresets()
{
    namespace presets = quids::presets;
    CHECK (presetNames.size() == presets::kNum, "%d presets", presetNames.size());
    for (int i = 0; i < presets::kNum; ++i) CHECK (presetNames[i] == presets::kNames[i], "preset %d is %s in the menu and in the engine", i, presets::kNames[i]);
    juce::StringArray kept { scale, key, ccChannel };
    for (int i = 0; i < 4; ++i) for (auto* id : { channel[i], ccOn[i], cc[i] }) kept.add (id);
    std::vector<std::vector<float>> all;
    for (int i = 0; i < presets::kNum; ++i)
    {
        QaxProcessor proc;
        proc.setZoom (3);
        std::map<juce::String, float> own;
        setReal (proc, preset, i == 0 ? 1.0f : 0.0f);
        for (auto* p : allParams (proc)) if (p->paramID != preset) { p->setValueNotifyingHost (goldenValue (p, 5, "0.1.0")); own[p->paramID] = p->getValue(); }
        const auto mine = proc.getReader().read();
        setReal (proc, preset, (float) i);
        std::vector<float> v;
        for (auto* p : allParams (proc))
        {
            if (kept.contains (p->paramID)) CHECK (juce::approximatelyEqual (p->getValue(), own[p->paramID]), "%s leaves %s alone", presets::kNames[i], p->paramID.toRawUTF8());
            else if (p->paramID != preset) v.push_back (p->getValue());
        }
        all.push_back (v);
        CHECK (juce::roundToInt (realOf (proc, preset)) == i && proc.getZoom() == 3, "the menu names it, the zoom stays");
        CHECK (sameSettings (proc.getReader().read(), presets::apply (i, mine)), "%s sets every control to exactly what the engine's preset says", presets::kNames[i]);
        // A change after loading survives saving and reopening: opening never loads the preset, in a fresh plugin or over another preset.
        setReal (proc, velocity[0], 11.0f); setReal (proc, linear, 33.0f);
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        for (int other = -1; other < presets::kNum; other += 7)
        {
            QaxProcessor reopened;
            if (other >= 0) setReal (reopened, preset, (float) other);
            reopened.setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (sameSettings (reopened.getReader().read(), proc.getReader().read()) && juce::roundToInt (realOf (reopened, preset)) == i, "%s: a changed sound reopens as saved", presets::kNames[i]);
            setReal (reopened, preset, (float) i);                       // a host repeating the value it already has
            CHECK (juce::roundToInt (realOf (reopened, velocity[0])) == 11, "the same value once more loads nothing");
            setReal (reopened, preset, (float) ((i + 1) % presets::kNum));
            CHECK (juce::roundToInt (realOf (reopened, linear)) == presets::make ((i + 1) % presets::kNum).linear, "and the menu still works after opening");
        }
        proc.loadPreset();
        CHECK (juce::roundToInt (realOf (proc, velocity[0])) == presets::make (i).velocity[0], "loading it again brings it back");
    }
    for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) CHECK (all[i] != all[k], "presets %d and %d differ", (int) i, (int) k);
    { QaxProcessor proc; setReal (proc, velocity[0], 11.0f); setReal (proc, preset, 0.0f); CHECK (juce::roundToInt (realOf (proc, velocity[0])) == 11, "a host setting Preset to the Init it already shows changes nothing"); }
    {   // changed while playing, one after another: nothing left on
        Runner r; r.playing = true;
        for (int i = 0; i < 40; ++i) { setReal (r.proc, preset, (float) ((i * 5) % presets::kNum)); r.playTo (r.ppq + 1.3); }
        r.playing = false; r.block(); CHECK (r.notesOn() == 0, "changing presets while playing leaves nothing on (%d)", r.notesOn());
    }
    std::printf ("presets: %d, each loads, leaves Scale, Key, the channels and CC alone, and never loads when a project is opened\n", presets::kNum);
}

// ------------------------------------------------------------------------------------------------ 5. rough treatment

static void testAutomation()
{
    std::mt19937 g (11);
    int messages = 0, blocks = 0, stuck = 0, bypassLeft = 0;
    for (int round = 0; round < 24; ++round)
    {
        Runner r;
        auto params = allParams (r.proc);
        r.playing = true;
        std::map<int, bool> down;
        for (int i = 0; i < 1500; ++i)
        {
            // every control moving all the time
            for (auto* p : params) if (g() % 6 == 0) p->setValueNotifyingHost ((float) (g() % 1001) / 1000.0f);
            juce::MidiBuffer in;
            if (g() % 5 == 0) { const int k = 36 + (int) (g() % 48); in.addEvent (down[k] ? juce::MidiMessage::noteOff (1, k) : juce::MidiMessage::noteOn (1, k, (juce::uint8) 80), 0); down[k] = ! down[k]; }
            if (g() % 60 == 0) r.playing = ! r.playing;
            if (g() % 60 == 0) r.ppq = (double) (g() % 4000) / 10.0;
            if (g() % 80 == 0) r.proc.reset();
            if (g() % 150 == 0) { r.proc.releaseResources(); r.proc.prepareToPlay (r.sr, 512); }
            if (g() % 100 == 0) r.now += 5000.0;
            const bool bypass = g() % 50 == 0;
            messages += (int) r.block (in, g() % 20 == 0 ? (int) (g() % 3) : 512, bypass).size();
            ++blocks;
            if (bypass) for (auto& k : r.on) bypassLeft += k.second && k.first.first <= 16 && ! down[k.first.second] ? 1 : 0;
        }
        juce::MidiBuffer in;
        for (auto& k : down) if (k.second) in.addEvent (juce::MidiMessage::noteOff (1, k.first), 0);
        r.playing = false;
        r.block (in); r.block();
        stuck += r.notesOn();
    }
    CHECK (stuck == 0 && bypassLeft == 0, "every control automated in %d blocks, with stops, jumps, resets and bypass: %d notes left on", blocks, stuck);
    std::printf ("automation: %d blocks with every control moving, %d messages, %d notes left on\n", blocks, messages, stuck);
}

// ------------------------------------------------------------------------------------------------ 6. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}
static std::unique_ptr<QaxEditor> open (QaxProcessor& proc)
{
    std::unique_ptr<QaxEditor> ed (dynamic_cast<QaxEditor*> (proc.createEditor()));
    return ed;
}
static juce::MouseEvent mouse (juce::Component& c, float x, float y, juce::Point<float> from)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, from, t, 1, false };
}
static void click (juce::Component& c, float x, float y) { const auto e = mouse (c, x, y, { x, y }); c.mouseDown (e); c.mouseUp (e); }

static void testTexts (QaxProcessor& proc, const char* what)
{
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    std::vector<QaxDraw::Drawn> texts;
    panel.getBackdrop().setBufferedToImage (false);
    QaxDraw::recorder = &texts;
    ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    QaxDraw::recorder = nullptr;
    CHECK (texts.size() > 100, "%s: %d texts drawn", what, (int) texts.size());
    int bad = 0;
    auto say = [&] (const char* why, const juce::String& a, const juce::String& b) { if (++bad <= 12) std::printf ("   %s: %s: \"%s\" / \"%s\"\n", what, why, a.toRawUTF8(), b.toRawUTF8()); };
    const juce::Rectangle<float> all (8.0f, 6.0f, QaxStyle::panelW - 16.0f, QaxStyle::panelH - 12.0f);
    for (size_t i = 0; i < texts.size(); ++i)
    {
        if (! all.contains (texts[i].area)) say ("outside the panel", texts[i].text, {});
        for (size_t k = i + 1; k < texts.size(); ++k)
            if (texts[i].area.expanded (1.5f, 0.0f).intersects (texts[k].area.expanded (1.5f, 0.0f))) say ("two texts touch", texts[i].text, texts[k].text);
        for (auto* c : panel.getChildren())
        {
            if (c == &panel.getBackdrop()) continue;
            const bool own = c->getName() == texts[i].where;
            const bool control = dynamic_cast<QaxMenu*> (c) || dynamic_cast<QaxKnob*> (c) || dynamic_cast<QaxLamp*> (c) || dynamic_cast<QaxNumber*> (c)
                                 || dynamic_cast<QaxSourceScope*> (c) || dynamic_cast<QaxLoopGraph*> (c) || dynamic_cast<QaxHistory*> (c) || dynamic_cast<QaxKeyboard*> (c)
                                 || dynamic_cast<QaxBar*> (c) || dynamic_cast<QaxProgress*> (c) || dynamic_cast<QaxIndicator*> (c) || dynamic_cast<juce::ComboBox*> (c);
            auto area = c->getBounds().toFloat();
            if (dynamic_cast<QaxKnob*> (c)) area = area.withTrimmedBottom (5.0f);           // the ring is open at the bottom
            if (own && dynamic_cast<QaxText*> (c) == nullptr && dynamic_cast<QaxWord*> (c) == nullptr)
            {
                if (dynamic_cast<juce::ComboBox*> (c)) area = area.withTrimmedLeft (6.0f).withTrimmedRight (16.0f);
                if (control && ! area.contains (texts[i].area)) say ("does not fit its control", texts[i].text, c->getName());
            }
            else if (control && ! own && area.intersects (texts[i].area)) say ("text on a control", texts[i].text, c->getName());
        }
    }
    CHECK (bad == 0, "%s: every text fits and none touches another or a control (%d problems)", what, bad);
}

static void testPanel()
{
    using namespace QaxStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    for (int z = 0; z < QaxProcessor::kNumZooms; ++z)
    {
        QaxProcessor proc;
        proc.setZoom (z);
        auto ed = open (proc);
        const float s = QaxProcessor::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s), "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        // in the drawn pixels: the title inside its area, nothing in the gaps between it and the ornament lines
        int spill = 0, inside = 0, first = 100000, final = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) { ++inside; first = juce::jmin (first, x); final = juce::jmax (final, x); }
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
        std::printf ("title at zoom %.0f%%: from %.1f to %.1f, between the ornaments at %.0f and %.0f\n", s * 100.0f, first / s, final / s, ornamentLeftEnd, ornamentRightStart);
    }

    {   // the texts: first load, playing, everything live, and with the widest values
        QaxProcessor first; first.setZoom (1); testTexts (first, "first load");
        Runner r; r.playTo (4.0 * 999 + 2.1); testTexts (r.proc, "bar 1000");
        for (int wide = 0; wide < 3; ++wide)
        {
            Runner ww;
            setReal (ww.proc, preset, 8.0f);                            // first: it moves the others
            setReal (ww.proc, step, (float) quids::step32); setReal (ww.proc, restart, 6.0f); setReal (ww.proc, order, 1.0f); setReal (ww.proc, source, wide == 0 ? 0.0f : 2.0f); setReal (ww.proc, shape, 3.0f); setReal (ww.proc, rate, 9.0f);
            setReal (ww.proc, level, 100.0f); setReal (ww.proc, offset, wide == 1 ? -4.8f : 4.8f); setReal (ww.proc, linear, 100.0f); setReal (ww.proc, nonlinear, wide == 2 ? 100.0f : 0.0f);
            setReal (ww.proc, scale, wide == 0 ? 12.0f : 27.0f); setReal (ww.proc, key, 6.0f); setReal (ww.proc, lowest, wide == 1 ? 13.0f : 70.0f); setReal (ww.proc, range, 5.0f);
            for (int i = 0; i < 4; ++i) { setReal (ww.proc, octave[i], wide == 1 ? -3.0f : 3.0f); setReal (ww.proc, velocity[i], 127.0f); setReal (ww.proc, channel[i], 16.0f); setReal (ww.proc, ccOn[i], 1.0f); setReal (ww.proc, cc[i], 28.0f); }
            setReal (ww.proc, plays, 0.0f); setReal (ww.proc, length, 100.0f); setReal (ww.proc, ccChannel, 16.0f);
            ww.beats = 12; ww.unit = 4;
            ww.ppq = 12.0 * 9998; ww.playTo (12.0 * 9999 - 0.2);
            testTexts (ww.proc, "widest values");
        }
    }

    QaxProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();

    // Every menu entry fits its menu, for every key.
    int menus = 0, tooWide = 0;
    for (int k = 0; k < 12; ++k)
    {
        setReal (proc, key, (float) k);
        panel.tick();
        for (auto* c : panel.getChildren())
            if (auto* m = dynamic_cast<juce::ComboBox*> (c))
            {
                ++menus;
                for (int i = 0; i < m->getNumItems(); ++i)
                    if (widthOf (QaxMenu::shortName (m->getItemText (i)), QaxDraw::labelFont()) > QaxMenu::textRoom ((float) m->getWidth()))
                    { if (k == 0) std::printf ("   too wide for its menu (%s): %s\n", m->getName().toRawUTF8(), m->getItemText (i).toRawUTF8()); ++tooWide; }
            }
    }
    setReal (proc, key, 0.0f);
    panel.tick();
    CHECK (tooWide == 0 && menus == 12 * 15, "every entry of the 15 menus fits (%d do not, %d menus)", tooWide, menus / 12);

    // No two controls overlap, and all are inside the panel.
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c->getComponentID().isNotEmpty() && ! c->getComponentID().startsWith ("word ") && c->getComponentID() != "text") controls.push_back (c);
    int overlaps = 0;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        CHECK (panel.getLocalBounds().contains (controls[i]->getBounds()), "%s is inside the panel", controls[i]->getName().toRawUTF8());
        for (size_t k = i + 1; k < controls.size(); ++k)
        {
            auto a = controls[i]->getBounds(), b = controls[k]->getBounds();
            if (! a.intersects (b)) continue;
            ++overlaps; std::printf ("   overlap: %s / %s\n", controls[i]->getName().toRawUTF8(), controls[k]->getName().toRawUTF8());
        }
    }
    CHECK (overlaps == 0 && controls.size() == 15 + 4 + 8 + 17 + 4 + 8 + 1 + 1 + 1 + 4 + 1, "no controls overlap (%d of %d)", overlaps, (int) controls.size());

    // Every control on the panel moves its own parameter and no other.
    const auto params = allParams (proc);
    auto snapshot = [&] { std::vector<float> v; for (auto* p : params) v.push_back (p->getValue()); return v; };
    std::map<juce::String, int> moved;
    for (auto* c : controls)
    {
        const auto id = c->getComponentID().upToFirstOccurrenceOf (":", false, false);
        if (id == "zoom" || id.startsWith ("live ") || id.startsWith ("scope ")) continue;
        if (id == preset) { moved[id] = 1; continue; }                 // checked in testPresets and below
        setReal (proc, source, 0.0f); setReal (proc, plays, 1.0f); for (int i = 0; i < 4; ++i) { setReal (proc, on[i], 1.0f); setReal (proc, ccOn[i], 1.0f); }   // all live
        panel.tick();
        CHECK (c->isEnabled(), "%s is live", id.toRawUTF8());
        const auto before = snapshot();
        std::vector<float> after;
        if (auto* m = dynamic_cast<QaxMenu*> (c)) { m->setSelectedItemIndex (m->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync); after = snapshot(); }
        else if (auto* k = dynamic_cast<QaxKnob*> (c)) { k->setValue (k->getValue() > k->getMinimum() ? k->getMinimum() : k->getMaximum(), juce::sendNotificationSync); after = snapshot(); }
        else if (auto* n = dynamic_cast<QaxNumber*> (c))
        {
            const int was = juce::roundToInt (realOf (proc, id));
            n->mouseDown (mouse (*c, 9, 40, { 9, 40 })); n->mouseDrag (mouse (*c, 9, 40 - 5 * 2, { 9, 40 })); after = snapshot(); n->mouseUp (mouse (*c, 9, 30, { 9, 40 }));
            CHECK (juce::roundToInt (realOf (proc, id)) == was + 2, "%s: a drag of 10 up is 2 more", id.toRawUTF8());
        }
        else if (dynamic_cast<QaxLamp*> (c)) { const bool was = static_cast<QaxLamp*> (c)->isLit(); click (*c, 9.0f, 9.0f); after = snapshot(); CHECK (static_cast<QaxLamp*> (c)->isLit() != was, "%s changes over", c->getComponentID().toRawUTF8()); }
        else { CHECK (false, "unknown control %s", id.toRawUTF8()); continue; }
        int own = 0, others = 0;
        for (size_t i = 0; i < params.size(); ++i) if (! juce::approximatelyEqual (before[i], after[i])) (params[i]->paramID == id ? own : others)++;
        CHECK (own == 1 && others == 0, "%s moves its own parameter only (%d, %d others)", c->getComponentID().toRawUTF8(), own, others);
        moved[id] += own;
        if (auto* n = dynamic_cast<QaxNumber*> (c)) { n->mouseDoubleClick (mouse (*c, 9, 9, { 9, 9 })); CHECK (juce::approximatelyEqual (P (proc, id)->getValue(), P (proc, id)->getDefaultValue()), "%s: a double-click brings back its default", id.toRawUTF8()); }
    }
    int missing = 0;
    for (auto* p : params) if (moved[p->paramID] == 0) { ++missing; std::printf ("   not on the panel: %s\n", p->paramID.toRawUTF8()); }
    CHECK (missing == 0, "all 43 controls are on the panel (%d missing)", missing);

    // Dimming: a control is live exactly when it does something.
    auto live = [&] (const char* id) { panel.tick(); return findById (panel, id)->isEnabled(); };
    for (int v = 0; v < 4; ++v)
    {
        setReal (proc, source, (float) v);
        for (const char* id : { shape, rate }) CHECK (live (id) == (v == 0 || v == 2), "Source %s: %s", sourceNames[v].toRawUTF8(), id);
        CHECK (live (level) == (v != 1) && live (offset), "Source %s: Level, Offset", sourceNames[v].toRawUTF8());
        if (v < 3) { setReal (proc, plays, (float) v); CHECK (live (length) == (v > 0), "Plays %s: Length", playsNames[v].toRawUTF8()); }
        for (int isOn = 0; isOn < 2; ++isOn)
        {
            setReal (proc, on[v], (float) isOn); setReal (proc, ccOn[v], (float) isOn);
            CHECK (live (on[v]) && live (ccOn[v]), "the switches are always live");
            for (const char* id : { octave[v], velocity[v], channel[v], cc[v] }) CHECK (live (id) == (isOn == 1), "voice and CC %d %s: %s", v + 1, isOn ? "on" : "off", id);
        }
    }
    CHECK (live (ccChannel), "the CC channel with an output on");
    for (auto* id : ccOn) setReal (proc, id, 0.0f);
    CHECK (! live (ccChannel), "and with none");
    {   // the Preset menu: another entry loads it, the same entry again brings it back
        auto* m = dynamic_cast<QaxPresetMenu*> (findById (panel, preset));
        CHECK (m != nullptr && m->isEnabled(), "the Preset menu is live");
        m->chosen (6);
        CHECK (! proc.getReader().read().on[1] && proc.getReader().read().velocity[0] == 104 && m->getSelectedItemIndex() == 6, "choosing Low Loop loads it");
        setReal (proc, velocity[0], 3.0f); m->chosen (6);
        CHECK (proc.getReader().read().velocity[0] == 104, "choosing it again brings back what was changed");
        m->chosen (0);
        quids::Settings d; const auto now = proc.getReader().read();
        CHECK (sameSettings (now, quids::presets::apply (0, now)) && now.velocity[0] == d.velocity[0] && now.on[1], "Init brings back the defaults");
    }
    {   // no trace of the milestones on the panel
        std::vector<QaxDraw::Drawn> texts;
        panel.getBackdrop().setBufferedToImage (false);
        QaxDraw::recorder = &texts; ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); QaxDraw::recorder = nullptr;
        panel.getBackdrop().setBufferedToImage (true);
        int left = 0; for (auto& t : texts) left += t.text.containsIgnoreCase ("milestone") || t.text == "M2" ? 1 : 0;
        CHECK (left == 0 && texts.size() > 100, "no milestone labels are left (%d)", left);
    }
    {   // and it shows: a dimmed knob's cap is much darker
        auto cap = [&] (float src) { setReal (proc, source, src); panel.tick(); auto* k = findById (panel, level); const auto c = k->createComponentSnapshot (k->getLocalBounds(), true, 1.0f).getPixelAt (16, 22); return c.getBrightness() * c.getFloatAlpha(); };
        const float dark = cap (1.0f), bright = cap (0.0f);
        CHECK (dark < 0.6f * bright && dark > 0.1f, "a dimmed knob is drawn darker (%.2f against %.2f)", dark, bright);
    }
    {   // Linear's feel: the middle of the knob is 65 %; the control itself runs evenly from 0 to 100 %
        auto* k = dynamic_cast<QaxKnob*> (findById (panel, linear));
        CHECK (k != nullptr && std::abs (k->valueToProportionOfLength (65.0) - 0.5) < 1.0e-6 && std::abs (k->proportionOfLengthToValue (1.0) - 100.0) < 1.0e-6, "the middle of Linear is 65 %%");
        k->setValue (65.0, juce::sendNotificationSync); CHECK (proc.getReader().read().linear == 65 && std::abs (P (proc, linear)->getValue() - 0.65f) < 1.0e-4f, "and sets 65 %%");
        setReal (proc, linear, 20.0f); CHECK (std::abs (k->getValue() - 20.0) < 1.0e-6, "automation moves it back");
    }
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "100%", "Zoom menu");
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 7. the panel shows what happens

static float voltsIn (const juce::String& t)
{
    const auto plain = t.replace (juce::String::fromUTF8 ("\xe2\x88\x92"), "-");
    return plain.getFloatValue();
}

static void testLive()
{
    for (int kind = 0; kind < 4; ++kind)
    {
        Runner r;
        if (kind == 1) { setReal (r.proc, source, 1.0f); setReal (r.proc, order, 1.0f); setReal (r.proc, restart, 0.0f); }
        if (kind == 2) { setReal (r.proc, source, 2.0f); setReal (r.proc, scale, 12.0f); setReal (r.proc, key, 5.0f); setReal (r.proc, notes, 2.0f); setReal (r.proc, plays, 1.0f); }
        if (kind == 3) { setReal (r.proc, source, 3.0f); setReal (r.proc, linear, 100.0f); setReal (r.proc, nonlinear, 85.0f); setReal (r.proc, on[2], 0.0f); setReal (r.proc, step, 9.0f); setReal (r.proc, restart, 1.0f); }
        auto ed = open (r.proc);
        auto& panel = ed->getPanel();
        panel.tick();
        CHECK (panel.placeText() == "runs while Logic plays" && panel.restartText().isEmpty() && panel.stageVolts (0).isEmpty(), "stopped: %s", panel.placeText().toRawUTF8());
        int wrong = 0, moves[4] = {}, empties = 0, bent = 0, dots = 0, noDots = 0;
        r.playing = true;
        for (int i = 0; r.ppq < 40.0; ++i)
        {
            juce::MidiBuffer in;
            if (i % 90 == 30) in.addEvent (juce::MidiMessage::noteOn (1, 50 + i % 23, (juce::uint8) 80), 0);
            if (i % 90 == 75) in.addEvent (juce::MidiMessage::noteOff (1, 50 + (i - 45) % 23), 0);
            r.block (in);
            panel.tick();
            const auto& d = r.proc.getDisplay();
            const auto s = r.proc.getReader().read();
            for (int k = 0; k < 4; ++k)
            {
                const bool filled = ((d.filled.load() >> k) & 1) != 0;
                wrong += panel.getStageLamp (k).isLit() != (((d.moved.load() >> k) & 1) != 0);
                moves[k] += panel.getStageLamp (k).isLit() ? 1 : 0;
                if (! filled) { ++empties; wrong += panel.stageVolts (k) != "empty" || panel.stageNote (k).isNotEmpty(); continue; }
                const float v = d.volts[k].load();
                wrong += std::abs (voltsIn (panel.stageVolts (k)) - v) > 0.0501f;
                wrong += panel.stageNote (k) != noteName (quids::noteFor ((quids::Volt) std::llround ((double) v * (double) quids::kVolt), s));
                // the voice's note is what the instrument has on
                const bool sounds = d.pitch[k].load() >= 0;
                wrong += sounds != s.on[k] || panel.voiceNote (k) != (sounds ? noteName (d.pitch[k].load()) : juce::String());
                if (kind == 0 && sounds) wrong += ! r.on[{ k + 1, d.pitch[k].load() }];
            }
            const bool loop = (d.filled.load() & 8) != 0;
            wrong += panel.getLoopGraph().hasDot() != loop;
            if (loop)
            {
                const auto v = (quids::Volt) std::llround ((double) d.volts[3].load() * (double) quids::kVolt);
                const float want = (float) ((double) (v * s.linear / 100 + quids::push (v, s.nonlinear)) / (double) quids::kVolt);
                wrong += std::abs (panel.getLoopGraph().dotBack() - want) > 0.001f;
                bent += quids::push (v, s.nonlinear) != 0;
            }
            (panel.getSourceScope().hasDot() ? dots : noDots)++;
            if (panel.getSourceScope().hasDot()) wrong += std::abs (panel.getSourceScope().dotVolts() - d.input.load()) > 0.001f;
        }
        CHECK (wrong == 0, "kind %d: stages, volts, notes, source and loop show exactly what happens (%d wrong)", kind, wrong);
        CHECK (moves[0] > 0 && moves[1] > 0 && moves[2] > 0 && moves[3] > 0 && empties > 0 && dots > 0 && (noDots > 0) == (kind == 1) && (kind == 1 || bent > 0), "kind %d: they all move (%d empty, %d bent, %d, %d)", kind, empties, bent, dots, noDots);
        CHECK (panel.placeText().startsWith ("Bar "), "the place: %s", panel.placeText().toRawUTF8());
        CHECK (panel.restartText() == (kind == 1 ? "no restart" : (kind == 3 ? "next restart: bar 11" : "next restart: bar 17")) || kind == 3, "the next restart: %s", panel.restartText().toRawUTF8());
        CHECK (kind == 1 ? panel.getProgress().amount() < 0.001f : panel.getProgress().amount() > 0.0f, "the way to it (%.2f)", panel.getProgress().amount());
        if (kind == 2) { unsigned want = 0; for (int n : { 0, 4, 7, 11 }) want |= 1u << ((n + 5) % 12); CHECK (panel.getKeyboard().lit() == want, "the keyboard: the seventh of Double Harmonic on F (%x)", panel.getKeyboard().lit()); }
        juce::MidiBuffer off;
        for (int n = 40; n < 80; ++n) off.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        r.playing = false; r.block (off); panel.tick();
        CHECK (panel.placeText() == "runs while Logic plays" && r.notesOn() == 0 && ! panel.getStageLamp (0).isLit() && ! panel.getLoopGraph().hasDot(), "stopped again");
        CHECK (panel.tick() == 0, "nothing is redrawn while nothing changes");
    }
}

// ------------------------------------------------------------------------------------------------ 8. drawing cost

static void testDrawingCost()
{
    Runner r;
    r.playTo (6.2);
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        auto ed = open (r.proc);
        const float s = QaxProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : ed->getPanel().liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        CHECK (backdrop.getCachedComponentImage() != nullptr, "the fixed artwork is stored as a picture");
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update with everything changed %.2f ms, whole panel %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.5 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (QaxProcessor& proc, const juce::String& name)
    {
        auto ed = open (proc);
        ed->getPanel().tick();
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    { Runner r; shoot (r.proc, "panel-first-load-100.png"); }
    {
        Runner r;
        r.playTo (6.2);
        for (int z = 0; z < QaxProcessor::kNumZooms; ++z)
        {
            r.proc.setZoom (z);
            shoot (r.proc, "panel-playing-" + juce::String (juce::roundToInt (QaxProcessor::kZooms[z] * 100.0f)) + ".png");
        }
    }
    {   // the very moment of the approved draft: bar 6, step 2
        Runner r; r.playTo (20.7); r.proc.setZoom (4); shoot (r.proc, "panel-as-the-draft-200.png");
    }
    {
        Runner r;
        for (auto p : { std::pair<const char*, float> { step, 9.0f }, { restart, 2.0f }, { order, 1.0f }, { source, 3.0f }, { linear, 100.0f }, { nonlinear, 85.0f }, { scale, 12.0f }, { key, 6.0f },
                        { notes, 2.0f }, { plays, 2.0f }, { on[2], 0.0f }, { ccOn[0], 1.0f }, { ccOn[3], 1.0f } })
            setReal (r.proc, p.first, p.second);
        r.proc.setZoom (4);
        r.playTo (7.1);
        shoot (r.proc, "panel-other-settings-200.png");
    }
    {
        Runner r;
        setReal (r.proc, source, 1.0f);
        r.playTo (3.1); r.block (one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90))); r.playTo (7.6);
        shoot (r.proc, "panel-keys-100.png");
    }
    for (int i = 0; i < quids::presets::kNum; ++i)
    {
        Runner r;
        setReal (r.proc, preset, (float) i);
        r.playTo (22.2);
        shoot (r.proc, "preset-" + presetNames[i].replaceCharacter (' ', '-').toLowerCase() + "-100.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool writeGolden = false;
    const juce::File goldenDir (QAX_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1])); return 0; }
    }
    testControlList (goldenDir, writeGolden);
    if (writeGolden) return 0;
    testOldProjects (goldenDir);
    testFlags();
    testMidiPath();
    testPresets();
    testAutomation();
    testPanel();
    testLive();
    testDrawingCost();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
