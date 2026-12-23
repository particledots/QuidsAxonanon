// The Quids Axonanon panel. Laid out at 1040 x 760 units like the approved draft (2026-12-22) and scaled to the window by the
// Zoom menu (75% to 200%). Built like 8-Bit Cyfucked's.
//
// Drawing is split so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, flow lines) is a child component drawn once into a stored picture (redrawn
//     only when the window opens or the zoom changes);
//   - 30 times a second the live parts (stages, voices, pictures, values, the place in the song) look at the plugin, and each
//     redraws itself only if what it shows has changed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class QaxPanel : public juce::Component, private juce::Timer
{
public:
    explicit QaxPanel (QaxProcessor&);
    ~QaxPanel() override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    QaxIndicator& getStageLamp (int i) { return *stageLamps[(size_t) i]; }
    juce::String stageVolts (int i) const { return stageValues[(size_t) i]->shown(); }
    juce::String stageNote (int i) const { return stageNotes[(size_t) i]->shown(); }
    juce::String voiceNote (int i) const { return voiceNotes[(size_t) i]->shown(); }
    QaxSourceScope& getSourceScope() { return *sourceScope; }
    QaxLoopGraph& getLoopGraph() { return *loopGraph; }
    QaxKeyboard& getKeyboard() { return *keyboard; }
    QaxProgress& getProgress() { return *progress; }
    juce::String placeText() const { return place->shown(); }
    juce::String restartText() const { return nextRestart->shown(); }
    juce::Array<juce::Rectangle<int>> liveAreas() const;       // everything that can change by itself
    int tick();                                                // what the timer does; returns how many parts were redrawn

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (QaxPanel& p) : owner (p) { setName ("artwork"); }
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        QaxPanel& owner;
    };
    using Group = std::vector<juce::Component*>;

    void timerCallback() override { tick(); }
    juce::RangedAudioParameter& param (const juce::String& id);
    template <typename T> T& own (T* c, const juce::String& id, juce::Rectangle<int> r);
    QaxKnob& knob (const juce::String& id, int cx, int cy, int skirt, double middle = 0.0);
    QaxMenu& menu (const juce::String& id, const juce::StringArray& items, int x, int y, int w);
    QaxLamp& lampAt (const juce::String& id, int cx, int cy);
    QaxNumber& number (const juce::String& id, juce::Rectangle<int> r, juce::Justification, std::function<juce::String (int)> = {});
    QaxWord& word (const juce::String&, float x, float baseline, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::centredLeft);
    QaxText& text (std::function<juce::String()>, juce::Rectangle<int> r, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::centred);
    void updateDims();
    void paintBackdrop (juce::Graphics&);

    QaxProcessor& proc;
    QaxLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live*> live;
    juce::ComboBox zoomMenu;
    std::vector<QaxIndicator*> stageLamps;
    std::vector<QaxText*> stageValues, stageNotes, voiceNotes;
    QaxSourceScope* sourceScope = nullptr;
    QaxLoopGraph* loopGraph = nullptr;
    QaxKeyboard* keyboard = nullptr;
    QaxProgress* progress = nullptr;
    QaxText *place = nullptr, *nextRestart = nullptr;
    Group lfoParts, levelParts, lengthParts, ccChannelParts, voiceParts[4], ccParts[4];
};

class QaxEditor : public juce::AudioProcessorEditor
{
public:
    explicit QaxEditor (QaxProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    QaxPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    QaxProcessor& proc;
    QaxPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QaxEditor)
};
