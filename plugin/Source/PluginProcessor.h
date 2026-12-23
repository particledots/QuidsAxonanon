// What Logic sees: a MIDI effect (AU type aumi) with no audio. The four stages follow Logic's song position; the notes and CC
// are added to the MIDI stream at their exact samples. Keys can be the source; everything else passes through unchanged.
// Adapted from 8-Bit Cyfucked 0.2.0.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <quids/Engine.h>
#include "Parameters.h"

#include <atomic>
#include <functional>
#include <vector>

// What the panel shows (written by the audio thread after every block, read by the panel).
struct QaxDisplay
{
    std::atomic<bool> running { false }, enters { true };
    std::atomic<int> filled { 0 }, moved { 0 };                      // one bit per stage: holds a value; moved by the last step
    std::atomic<float> volts[quids::kStages] {};
    std::atomic<int> note[quids::kStages] {};                        // the note a stage's voltage stands for (before the voice's octave)
    std::atomic<int> pitch[quids::kVoices] { -1, -1, -1, -1 };       // what each voice plays, -1 = nothing
    std::atomic<float> input { 0.0f }, key { 0.0f }, lfoPlace { 0.0f };       // what stage 1 last took: volts, the key's part, the place in the LFO
    std::atomic<int> entry { 0 };                                    // the how-manieth new value since the restart
    std::atomic<int> bar { 1 }, step { 1 }, stepsInBar { 8 }, nextRestart { 0 };                 // where the last step was
    std::atomic<float> throughStretch { 0.0f };                      // 0..1 of the way to the next restart
    // Each voice at the last steps: a ring, the newest at count - 1.
    static constexpr int kHistory = 64;
    std::atomic<std::int8_t> history[quids::kVoices][kHistory] {};
    std::atomic<unsigned> count { 0 };
};

class QaxProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    QaxProcessor();
    ~QaxProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const QaxDisplay& getDisplay() const { return display; }
    const QaxParams::Reader& getReader() const { return reader; }

    // Loads the preset the Preset control names. Also happens by itself whenever that control changes (on the panel or by
    // automation), but never when a project is opened: then the saved settings count.
    void loadPreset();

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // If Logic stops calling the plugin for this long and then calls again, it starts afresh (a key released while the
    // plugin was not being run can never stay held). Replaceable for the checks.
    static constexpr double kGapMs = 1000.0;
    std::function<double()> clock = [] { return juce::Time::getMillisecondCounterHiRes(); };

private:
    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    void publish (quids::Tick barTicks, const quids::Settings&);
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override { loadPreset(); }
    int presetNow() const { return juce::roundToInt (apvts.getRawParameterValue (QaxParams::preset)->load()); }

    juce::AudioProcessorValueTreeState apvts;
    QaxParams::Reader reader { apvts };
    quids::Engine engine;            // used by the audio thread only
    std::vector<quids::InputEvent> events;
    std::vector<juce::MidiMessageMetadata> messages;
    juce::MidiBuffer out;
    std::atomic<bool> pendingReset { false }, opening { false };
    std::atomic<int> presetSeen { 0 };     // the same value once more is not a change
    std::atomic<int> zoom { kDefaultZoom };
    double rate = 48000.0, lastBpm = 120.0, lastCall = -1.0;
    unsigned stepsSeen = 0;
    QaxDisplay display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QaxProcessor)
};
