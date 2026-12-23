// The panel's own controls: knobs, menus, lamps, number fields, scopes and live texts, and the look of menus and pop-ups.
// Built on 8-Bit Cyfucked's (themselves Anamnesis 0.3.1's), drawn as in the draft approved on 2026-12-22.

#pragma once

#include "PluginProcessor.h"
#include "Style.h"

#include <functional>
#include <vector>

namespace QaxDraw
{
    // Every text on the panel is drawn through here, so the check program can list them and prove that each fits and none
    // touches another. x, y are inside `c`; the list holds panel units.
    struct Drawn { juce::String text; juce::Rectangle<float> area; juce::String where; };
    extern std::vector<Drawn>* recorder;                    // null except in the check program
    void put (const juce::Component& c, juce::Graphics&, const juce::String&, const juce::Font&, float x, float y, juce::Colour,
              juce::Justification = juce::Justification::centredLeft);

    // A disabled control is drawn in dimmed colours (not through a transparency layer, which costs far more to draw).
    inline juce::Colour shade (const juce::Component& c, juce::Colour colour) { return c.isEnabled() ? colour : colour.withMultipliedAlpha (QaxStyle::dimAlpha); }
    void lampFor (const juce::Component& c, juce::Graphics&, float cx, float cy, bool lit, float r);

    const juce::Font& sectionFont();    // section titles
    const juce::Font& labelFont();      // control labels and menus (10.5)
    const juce::Font& smallFont();      // values and notes (10)
    const juce::Font& tinyFont();       // 9.5
    const juce::Font& nameFont();       // Stage 1, Voice 1 (11.5)
    const juce::Font& bigFont();        // a voice's note (12)
    const juce::Font& noteFont();       // a stage's note (15)
}

class QaxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    QaxLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return QaxDraw::labelFont(); }
    juce::Font getPopupMenuFont() override { return QaxStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return QaxStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return QaxDraw::labelFont(); }
    void drawLabel (juce::Graphics&, juce::Label&) override;
};

// Anything that looks at the plugin 30 times a second and redraws itself only when what it shows has changed.
struct Live
{
    virtual ~Live() = default;
    virtual bool look() = 0;            // true: something changed (and it has asked to be redrawn)
};

// A knob bound to one parameter: a cream cap on a black skirt inside its gold range arc. The arc ends kRim units from the
// component's edge; the skirt's radius is (width / 2 - kRim - kGap).
class QaxKnob : public juce::Slider
{
public:
    // middle: the value at the middle of the knob's travel (0 = the ordinary middle). Only the knob's feel, not the control.
    QaxKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, double middle = 0.0);
    static constexpr int kRim = 1;
    static constexpr float kGap = 4.5f;
    static int sizeFor (int skirt) { return 2 * (skirt + 6); }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A menu bound to one parameter: item i is the parameter's lowest value + i.
class QaxMenu : public juce::ComboBox
{
public:
    QaxMenu (juce::RangedAudioParameter&, const juce::StringArray& items);
    void rename (const juce::StringArray& items);           // the same entries under other names
    static constexpr float textRoom (float width) { return width - 26.0f; }
    // What the closed menu shows: the long scale names in short ("Double Harmonic"); the open menu has them in full.
    static juce::String shortName (const juce::String&);
private:
    juce::RangedAudioParameter& param;
    const float lowest;
    juce::ParameterAttachment attachment;
};

// The Preset menu: choosing the entry already shown loads it again (to undo changes).
class QaxPresetMenu : public QaxMenu
{
public:
    QaxPresetMenu (juce::RangedAudioParameter& p, const juce::StringArray& items) : QaxMenu (p, items) {}
    std::function<void()> onSameAgain;
    void showPopup() override;
    void chosen (int itemIndex);                            // what picking an entry does
};

// An on / off lamp bound to a switch.
class QaxLamp : public juce::Component
{
public:
    QaxLamp (juce::RangedAudioParameter&, float radius);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    bool isLit() const { return lit; }
private:
    const float radius;
    bool lit = false;
    juce::ParameterAttachment attachment;
};

// A number to drag up or down (double-click: its default). For octave, velocity, the MIDI channels and CC numbers.
class QaxNumber : public juce::Component
{
public:
    QaxNumber (juce::RangedAudioParameter&, juce::Justification, std::function<juce::String (int)> asText);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    static constexpr float pixelsPerStep = 5.0f;
private:
    juce::RangedAudioParameter& param;
    const juce::Justification just;
    const std::function<juce::String (int)> toText;
    int value = 0, dragFrom = 0;
    bool dragging = false;
    juce::ParameterAttachment attachment;
};

// A lamp that shows something of the plugin: the stage that just moved.
class QaxIndicator : public juce::Component, public Live
{
public:
    QaxIndicator (std::function<bool()>, float radius);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isLit() const { return lit; }
private:
    std::function<bool()> source;
    const float radius;
    bool lit = false;
};

// What goes into stage 1: the LFO's cycle (moved by the key, with LFO + keys), the row of random voltages, or the key's voltage;
// the dot is the value stage 1 took last. -10 V to +10 V from bottom to top.
class QaxSourceScope : public juce::Component, public Live
{
public:
    explicit QaxSourceScope (QaxProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool hasDot() const { return dot; }
    float dotVolts() const { return volts; }
private:
    QaxProcessor& proc;
    quids::Settings now;
    bool first = true, dot = false;
    float volts = 0.0f, key = 0.0f, place = 0.0f;
    int entry = 0;
};

// The loop: stage 4's voltage across, what comes back into stage 1 upwards. Dashed: the Linear knob alone. The dot: now.
class QaxLoopGraph : public juce::Component, public Live
{
public:
    explicit QaxLoopGraph (QaxProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool hasDot() const { return dot; }
    float dotBack() const { return back (volts); }
private:
    float back (float stage4) const;
    QaxProcessor& proc;
    int linear = -1, nonlinear = -1;
    bool dot = false;
    float volts = 0.0f;
};

// A stage's voltage as a bar from the middle (0 V), -10 V to +10 V.
class QaxBar : public juce::Component, public Live
{
public:
    QaxBar (QaxProcessor&, int stage);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
private:
    QaxProcessor& proc;
    const int stage;
    int shown = 0;                                          // hundredths of a volt
};

// How far it is to the next restart.
class QaxProgress : public juce::Component, public Live
{
public:
    explicit QaxProgress (QaxProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    float amount() const { return shown; }
private:
    QaxProcessor& proc;
    float shown = 0.0f;
};

// What one voice played over the last 32 steps; the present note in blue.
class QaxHistory : public juce::Component, public Live
{
public:
    QaxHistory (QaxProcessor&, int voice);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    static constexpr int kSteps = 32;
private:
    QaxProcessor& proc;
    const int voice;
    unsigned seen = 0;
    int low = 0, span = 12, newest = -1;
    bool run = false;
};

// One octave of keys: a blue lamp on every note the voices may play.
class QaxKeyboard : public juce::Component, public Live
{
public:
    explicit QaxKeyboard (QaxProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    unsigned lit() const { return shown; }                  // one bit per note, C = bit 0
private:
    QaxProcessor& proc;
    unsigned shown = 0;
};

// A fixed word that dims together with its control.
class QaxWord : public juce::Component
{
public:
    QaxWord (juce::String, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
private:
    const juce::String text;
    const juce::Font font;
    const juce::Colour colour;
    const juce::Justification just;
};

// A text that follows the plugin (knob values, note names, the place in the song).
class QaxText : public juce::Component, public Live
{
public:
    QaxText (std::function<juce::String()>, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    const juce::String& shown() const { return text; }
private:
    std::function<juce::String()> source;
    const juce::Font font;
    juce::Colour colour;
    juce::Justification just;
    juce::String text;
};
