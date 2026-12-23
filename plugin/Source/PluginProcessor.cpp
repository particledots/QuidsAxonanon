#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <quids/Presets.h>

QaxProcessor::QaxProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "EightBitQaxucked", QaxParams::createLayout())
{
    events.reserve (4096);
    messages.reserve (4096);
    out.ensureSize (65536);
    presetSeen = presetNow();
    apvts.addParameterListener (QaxParams::preset, this);
}

QaxProcessor::~QaxProcessor()
{
    apvts.removeParameterListener (QaxParams::preset, this);
    cancelPendingUpdate();
}

void QaxProcessor::parameterChanged (const juce::String&, float value)
{
    const int now = juce::roundToInt (value);
    if (opening.load() || presetSeen.exchange (now) == now) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) loadPreset();
    else triggerAsyncUpdate();                               // automation: the controls are moved from the message thread
}

void QaxProcessor::loadPreset() { QaxParams::write (apvts, quids::presets::apply (presetNow(), reader.read())); }

bool QaxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so the
// next block starts by ending every note the plugin has on.
void QaxProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare (rate);
    out.ensureSize (65536);
}
void QaxProcessor::releaseResources() { pendingReset = true; }
void QaxProcessor::reset()            { pendingReset = true; }

void QaxProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void QaxProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void QaxProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void QaxProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : quids::Sink
    {
        juce::MidiBuffer& out;
        const std::vector<juce::MidiMessageMetadata>& messages;
        const std::vector<quids::InputEvent>& events;
        const int last;
        BufferSink (juce::MidiBuffer& o, const std::vector<juce::MidiMessageMetadata>& m, const std::vector<quids::InputEvent>& e, int l)
            : out (o), messages (m), events (e), last (l) {}
        void cc (int offset, int channel, int number, int value) override
        {
            out.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), juce::jlimit (0, last, offset));
        }
        void note (int offset, int channel, int number, int velocity) override
        {
            out.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (channel, number, (juce::uint8) velocity)
                                       : juce::MidiMessage::noteOff (channel, number), juce::jlimit (0, last, offset));
        }
        void pass (int i) override { const auto& m = messages[(size_t) i]; out.addEvent (m.data, m.numBytes, events[(size_t) i].offset); }
    };
}

void QaxProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    const double now = clock();
    if (lastCall >= 0.0 && now - lastCall > kGapMs) pendingReset = true;
    lastCall = now;
    if (pendingReset.exchange (false)) engine.requestReset();

    out.clear();
    events.clear();
    messages.clear();
    const int last = juce::jmax (0, numSamples - 1);
    for (const auto meta : midi)
    {
        quids::InputEvent e;
        e.offset = juce::jlimit (0, last, meta.samplePosition);
        messages.push_back (meta);                             // the bytes stay in `midi` until this block is done
        if (meta.numBytes > 3) { events.push_back (e); continue; }                 // sysex: only passes through
        const auto m = meta.getMessage();
        e.channel = (std::uint8_t) juce::jlimit (0, 15, m.getChannel() - 1);
        if (m.isNoteOn())                                   { e.type = quids::InputEvent::noteOn;  e.note = (std::uint8_t) m.getNoteNumber(); }
        else if (m.isNoteOff())                             { e.type = quids::InputEvent::noteOff; e.note = (std::uint8_t) m.getNoteNumber(); }   // includes velocity 0
        else if (m.isAllNotesOff() || m.isAllSoundOff())    e.type = quids::InputEvent::allNotesOff;
        events.push_back (e);
    }

    BufferSink sink (out, messages, events, last);
    quids::Block b;
    b.numSamples = numSamples;
    b.sampleRate = rate;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            b.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) lastBpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { b.ppq = *ppq; b.havePosition = true; }
            if (auto sig = pos->getTimeSignature()) { b.beats = sig->numerator; b.beatUnit = sig->denominator; }
            if (auto loop = pos->getLoopPoints())
            {
                b.looping = pos->getIsLooping();
                b.loopStart = loop->ppqStart;
                b.loopEnd = loop->ppqEnd;
            }
        }
    b.bpm = lastBpm;

    const auto settings = reader.read();
    if (bypassed) engine.bypass (events.data(), (int) events.size(), sink);
    else          engine.process (settings, b, events.data(), (int) events.size(), sink);
    midi.swapWith (out);

    publish (juce::jmax ((quids::Tick) 75, (quids::Tick) quids::kTicksPerQuarter * 4 * juce::jmax (1, b.beats) / juce::jmax (1, b.beatUnit)), settings);
}

void QaxProcessor::publish (quids::Tick bar, const quids::Settings& settings)
{
    const bool run = engine.running() && engine.stepsPlayed() > 0;
    if (run)
    {
        const auto& st = engine.stages();
        int filled = 0;
        for (int i = 0; i < quids::kStages; ++i)
        {
            filled |= st.filled[i] ? 1 << i : 0;
            display.volts[i].store ((float) ((double) st.v[i] / (double) quids::kVolt));
            display.note[i].store (quids::noteFor (st.v[i], settings));
            const int sounding = engine.soundingPitch (i);
            display.pitch[i].store (sounding >= 0 ? sounding : (settings.on[i] && st.filled[i] ? quids::voicePitch (st.v[i], i, settings) : -1));
        }
        display.filled.store (filled);
        display.moved.store ((int) engine.movedLast());
    }
    if (run && engine.stepsPlayed() != stepsSeen)
    {
        stepsSeen = engine.stepsPlayed();
        const auto e = engine.lastEntry();
        display.input.store ((float) ((double) e.input / (double) quids::kVolt));
        display.key.store ((float) ((double) e.key / (double) quids::kVolt));
        display.enters.store (e.enters);
        display.lfoPlace.store ((float) ((double) e.place / (double) e.cycle));
        display.entry.store ((int) (e.count & 0xFFFFFF));
        const auto at = engine.lastStepTick();
        auto barOf = [bar] (quids::Tick t) { auto n = t / bar; if (t < 0 && n * bar != t) --n; return n; };
        const auto length = quids::stepTicks (settings.step, bar), restart = quids::restartTicks (settings.restart, bar);
        display.bar.store ((int) barOf (at) + 1);
        display.step.store ((int) ((at - barOf (at) * bar) / length) + 1);
        display.stepsInBar.store ((int) ((bar + length - 1) / length));
        display.nextRestart.store (restart > 0 ? (int) barOf (engine.stretchStart() + restart) + 1 : 0);
        display.throughStretch.store (restart > 0 ? juce::jlimit (0.0f, 1.0f, (float) (at + length - engine.stretchStart()) / (float) restart) : 0.0f);
        const unsigned n = display.count.load();
        for (int i = 0; i < quids::kVoices; ++i) display.history[i][n % QaxDisplay::kHistory].store ((std::int8_t) display.pitch[i].load());
        display.count.store (n + 1);
    }
    if (! engine.running()) stepsSeen = engine.stepsPlayed();
    display.running.store (run);
}

void QaxProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void QaxProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            cancelPendingUpdate();
            opening = true;                                  // the saved settings, not the preset they once came from
            apvts.replaceState (tree);
            presetSeen = presetNow();
            opening = false;
        }
}

juce::AudioProcessorEditor* QaxProcessor::createEditor() { return new QaxEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QaxProcessor(); }
