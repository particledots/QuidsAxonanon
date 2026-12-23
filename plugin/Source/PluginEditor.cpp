#include "PluginEditor.h"

using namespace QaxStyle;
using namespace QaxDraw;

// ------------------------------------------------------------------------------------------------ the layout (units)

namespace
{
    constexpr auto kLeft = juce::Justification::centredLeft, kMid = juce::Justification::centred, kRight = juce::Justification::centredRight;

    struct Frame { float x, y, w, h; const char* title; float titleX; };
    constexpr Frame kSource  { 16, 62, 384, 170, "SOURCE", 32 },    kClock  { 412, 62, 198, 170, "CLOCK", 428 },
                    kLoop    { 622, 62, 402, 170, "FEEDBACK", 638 }, kStages { 16, 290, 766, 130, "STAGES", 108 },
                    kVoices  { 16, 450, 766, 196, "VOICES", 32 },   kNotes  { 796, 290, 228, 356, "NOTES", 812 },
                    kCc      { 16, 676, 1008, 68, "CC OUTPUTS", 32 };

    constexpr int kMenuH = 20, kBoxW = 138;
    constexpr int boxMid (int i) { return 160 + 180 * i; }             // the middle of stage i and voice i
    constexpr int boxLeft (int i) { return boxMid (i) - kBoxW / 2; }
    constexpr int ccX (int i) { return 44 + i * 212; }
    constexpr float kFlowY = 354.0f, kLinearLine = 250.0f, kNonlinearLine = 268.0f;

    // hopDown: the line's second point lies straight below its first, and the line hops over the lines at these heights.
    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, bool arrow, std::initializer_list<float> hopDown = {})
    {
        const std::vector<juce::Point<float>> v (pts);
        juce::Path p;
        p.startNewSubPath (v[0]);
        for (float y : hopDown)
        {
            p.lineTo (v[0].x, y - 5.0f);
            p.addCentredArc (v[0].x, y, 5.0f, 5.0f, 0.0f, 0.0f, juce::MathConstants<float>::pi, false);
        }
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        g.setColour (gold());
        const juce::PathStrokeType s (1.3f);
        g.strokePath (hopDown.size() == 0 ? p.createPathWithRoundedCorners (3.0f) : p, s);
        if (! arrow) return;
        const auto a = v[v.size() - 2], b = v.back();
        const float an = std::atan2 (b.y - a.y, b.x - a.x);
        juce::Path t;
        t.addTriangle (b, { b.x - 7.0f * std::cos (an - 0.45f), b.y - 7.0f * std::sin (an - 0.45f) }, { b.x - 7.0f * std::cos (an + 0.45f), b.y - 7.0f * std::sin (an + 0.45f) });
        g.fillPath (t);
    }

    juce::StringArray percents (int lo, int hi)
    {
        juce::StringArray a;
        for (int i = lo; i <= hi; ++i) a.add (juce::String (i) + "%");
        return a;
    }
    juce::StringArray lowestNotes()
    {
        juce::StringArray a;
        for (int i = QaxParams::kLowestFrom; i <= QaxParams::kLowestTo; ++i) a.add (QaxParams::noteName (i));
        return a;
    }
    const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    juce::String signedText (int v) { return v > 0 ? "+" + juce::String (v) : (v < 0 ? minus + juce::String (-v) : juce::String ("0")); }
    juce::String voltText (float v)
    {
        const int tenths = juce::roundToInt (v * 10.0f);
        return (tenths > 0 ? juce::String ("+") : (tenths < 0 ? minus : juce::String())) + juce::String (std::abs (tenths) / 10) + "." + juce::String (std::abs (tenths) % 10) + " V";
    }
}

// ------------------------------------------------------------------------------------------------ building the panel

juce::RangedAudioParameter& QaxPanel::param (const juce::String& id)
{
    auto* p = proc.getValueTreeState().getParameter (id);
    jassert (p != nullptr);
    return *p;
}

template <typename T> T& QaxPanel::own (T* c, const juce::String& id, juce::Rectangle<int> r)
{
    parts.emplace_back (c);
    c->setBounds (r);
    c->setComponentID (id);
    c->setName (id);
    addAndMakeVisible (*c);
    if (auto* l = dynamic_cast<Live*> (c)) live.push_back (l);
    return *c;
}

QaxKnob& QaxPanel::knob (const juce::String& id, int cx, int cy, int skirt, double middle)
{
    return own (new QaxKnob (proc.getValueTreeState(), id, middle), id, juce::Rectangle<int> (QaxKnob::sizeFor (skirt), QaxKnob::sizeFor (skirt)).withCentre ({ cx, cy }));
}
QaxMenu& QaxPanel::menu (const juce::String& id, const juce::StringArray& items, int x, int y, int w)
{
    return own (new QaxMenu (param (id), items), id, { x, y, w, kMenuH });
}
QaxLamp& QaxPanel::lampAt (const juce::String& id, int cx, int cy)
{
    return own (new QaxLamp (param (id), 4.0f), id, juce::Rectangle<int> (20, 20).withCentre ({ cx, cy }));
}
QaxNumber& QaxPanel::number (const juce::String& id, juce::Rectangle<int> r, juce::Justification j, std::function<juce::String (int)> asText)
{
    return own (new QaxNumber (param (id), j, std::move (asText)), id, r);
}
QaxWord& QaxPanel::word (const juce::String& s, float x, float baseline, const juce::Font& f, juce::Colour c, juce::Justification j)
{
    const int w = (int) std::ceil (widthOf (s, f)) + 4, ix = juce::roundToInt (x), b = juce::roundToInt (baseline);
    return own (new QaxWord (s, f, c, j), "word " + s, { j == kLeft ? ix : (j == kRight ? ix - w : ix - w / 2), b - 12, w, 16 });
}
// r: x, baseline, width, unused. The text stands on the baseline.
QaxText& QaxPanel::text (std::function<juce::String()> source, juce::Rectangle<int> r, const juce::Font& f, juce::Colour c, juce::Justification j)
{
    return own (new QaxText (std::move (source), f, c, j), "text", { r.getX(), r.getY() - 14, r.getWidth(), 18 });
}

QaxPanel::QaxPanel (QaxProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace QaxParams;
    const auto& d = proc.getDisplay();
    const auto cream = QaxStyle::text();
    auto percentOf = [] (juce::RangedAudioParameter* q) { return [q] { return juce::String (juce::roundToInt (q->convertFrom0to1 (q->getValue()))) + "%"; }; };

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // ---- header
    for (int i = 0; i < QaxProcessor::kNumZooms; ++i)
        zoomMenu.addItem (juce::String (juce::roundToInt (QaxProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (950, 17, 72, kMenuH);
    zoomMenu.setName ("zoom");
    zoomMenu.setComponentID ("zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    own (new QaxPresetMenu (param (preset), presetNames), preset, { 58, 17, 130, kMenuH }).onSameAgain = [this] { proc.loadPreset(); };

    // ---- source
    menu (source, sourceNames, 84, 80, 110);
    lfoParts.push_back (&word ("Shape", 32.0f, 122.0f, labelFont(), cream));
    lfoParts.push_back (&menu (shape, shapeNames, 84, 108, 110));
    lfoParts.push_back (&word ("Rate", 32.0f, 150.0f, labelFont(), cream));
    lfoParts.push_back (&menu (rate, rateNames, 84, 136, 110));
    sourceScope = &own (new QaxSourceScope (proc), "scope source", { 212, 80, 174, 58 });
    levelParts.push_back (&knob (level, 256, 170, 16));
    levelParts.push_back (&word ("Level", 256.0f, 203.0f, labelFont(), cream, kMid));
    levelParts.push_back (&text (percentOf (&param (level)), { 226, 217, 60, 0 }, smallFont(), muted()));
    knob (offset, 342, 170, 16);
    auto* o = &param (offset);
    text ([o] { return voltText (o->convertFrom0to1 (o->getValue())); }, { 312, 217, 60, 0 }, smallFont(), muted());

    // ---- clock
    menu (step, stepNames, 488, 80, 108);
    menu (restart, restartNames, 488, 108, 108);
    menu (order, orderNames, 488, 136, 108);
    progress = &own (new QaxProgress (proc), "live progress", { 428, 173, 168, 11 });
    place = &text ([&d]() -> juce::String
    {
        if (! d.running.load()) return "runs while Logic plays";
        const int n = d.stepsInBar.load();
        const juce::String bar = "Bar " + juce::String (d.bar.load());
        return n > 1 ? bar + ", step " + juce::String (d.step.load()) + " of " + juce::String (n) : bar;
    }, { 424, 200, 176, 0 }, smallFont(), muted());
    nextRestart = &text ([&d]() -> juce::String
    {
        if (! d.running.load()) return {};
        const int n = d.nextRestart.load();
        return n != 0 ? "next restart: bar " + juce::String (n) : juce::String ("no restart");
    }, { 424, 214, 176, 0 }, smallFont(), muted());

    // ---- feedback
    knob (linear, 672, 122, 25, 65.0);
    text (percentOf (&param (linear)), { 642, 184, 60, 0 }, smallFont(), muted());
    knob (nonlinear, 752, 122, 25);
    text (percentOf (&param (nonlinear)), { 722, 184, 60, 0 }, smallFont(), muted());
    loopGraph = &own (new QaxLoopGraph (proc), "scope loop", { 806, 80, 204, 112 });

    // ---- stages
    auto holds = [&d] (int i) { return d.running.load() && ((d.filled.load() >> i) & 1) != 0; };
    for (int i = 0; i < 4; ++i)
    {
        const int x = boxLeft (i);
        stageLamps.push_back (&own (new QaxIndicator ([&d, i] { return d.running.load() && ((d.moved.load() >> i) & 1) != 0; }, 5.0f), "live stage " + juce::String (i + 1),
                                    juce::Rectangle<int> (24, 24).withCentre ({ x + 16, 330 })));
        stageValues.push_back (&text ([&d, i, holds]() -> juce::String { return holds (i) ? voltText (d.volts[i].load()) : (d.running.load() ? "empty" : ""); }, { x + 12, 361, 50, 0 }, labelFont(), muted(), kLeft));
        stageNotes.push_back (&text ([&d, i, holds] { return holds (i) ? noteName (d.note[i].load()) : juce::String(); }, { x + kBoxW - 64, 361, 52, 0 }, noteFont(), cream, kRight));
        own (new QaxBar (proc, i), "live bar " + juce::String (i + 1), { x + 12, 373, kBoxW - 24, 11 });
    }
    auto* ord = &param (order);
    text ([ord]() -> juce::String
    {
        return ord->getValue() < 0.5f ? "Module order: the lamp goes round, one stage per step, so a new value enters on every fourth step"
                                      : "Classic order: every stage moves on at every step, so a new value enters on every step";
    }, { 100, 411, 600, 0 }, smallFont(), muted());

    // ---- voices. A voice that is off is dimmed.
    for (int i = 0; i < 4; ++i)
    {
        const int x = boxLeft (i);
        lampAt (on[i], x + 8, 478);
        auto& group = voiceParts[i];
        voiceNotes.push_back (&text ([&d, i] { const int n = d.pitch[i].load(); return d.running.load() && n >= 0 ? noteName (n) : juce::String(); }, { x + kBoxW - 40, 482, 40, 0 }, bigFont(), cream, kRight));
        group.push_back (voiceNotes.back());
        group.push_back (&own (new QaxHistory (proc, i), "scope voice " + juce::String (i + 1), { x, 492, kBoxW, 74 }));
        const int at[3] = { x + 18, x + kBoxW / 2 + 2, x + kBoxW - 18 };
        const char* names[3] = { "Octave", "Velocity", "Channel" };
        const char* ids[3] = { octave[i], velocity[i], channel[i] };
        for (int k = 0; k < 3; ++k)
        {
            group.push_back (&word (names[k], (float) at[k], 588.0f, smallFont(), cream, kMid));
            group.push_back (&number (ids[k], { at[k] - 16, 591, 32, 18 }, kMid, k == 0 ? std::function<juce::String (int)> (signedText) : nullptr));
        }
    }
    menu (plays, playsNames, 91, 618, 170);
    lengthParts.push_back (&word ("Length", 290.0f, 632.0f, labelFont(), cream));
    lengthParts.push_back (&menu (length, percents (5, 100), 335, 618, 64));

    // ---- notes
    menu (scale, scaleNames(), 864, 314, 146);
    menu (key, keyNames, 864, 344, 60);
    menu (notes, notesNames, 864, 374, 146);
    menu (lowest, lowestNotes(), 864, 404, 74);
    menu (range, rangeNames, 864, 434, 100);
    keyboard = &own (new QaxKeyboard (proc), "scope notes", { 815, 499, 189, 88 });

    // ---- CC outputs. Off: dimmed, but for the lamp.
    for (int i = 0; i < 4; ++i)
    {
        lampAt (ccOn[i], ccX (i), 702);
        ccParts[i].push_back (&number (cc[i], { ccX (i) + 96, 693, 80, 18 }, kRight, [] (int n) { return "CC " + juce::String (n) + " + " + juce::String (n + 32); }));
        ccParts[i].push_back (&own (new QaxBar (proc, i), "live cc " + juce::String (i + 1), { ccX (i) + 14, 716, 162, 11 }));
    }
    ccChannelParts.push_back (&word ("MIDI channel", 912.0f, 718.0f, labelFont(), cream));
    ccChannelParts.push_back (&number (ccChannel, { 984, 705, 26, 18 }, kLeft));

    updateDims();
    startTimerHz (30);
}

QaxPanel::~QaxPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// A control that does nothing at the moment is dimmed.
void QaxPanel::updateDims()
{
    const auto s = proc.getReader().read();
    auto set = [] (Group& group, bool live_) { for (auto* c : group) c->setEnabled (live_); };              // a disabled control draws itself dimmed
    set (lfoParts, s.usesLfo());
    set (levelParts, s.source != quids::sourceKeys);
    set (lengthParts, s.plays != quids::playsOnChange);
    for (int i = 0; i < 4; ++i) { set (voiceParts[i], s.on[i]); set (ccParts[i], s.ccOn[i]); }
    set (ccChannelParts, s.ccOn[0] || s.ccOn[1] || s.ccOn[2] || s.ccOn[3]);
}

int QaxPanel::tick()
{
    updateDims();
    int n = 0;
    for (auto* l : live) n += l->look() ? 1 : 0;
    return n;
}

juce::Array<juce::Rectangle<int>> QaxPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (auto* l : live) a.add (dynamic_cast<juce::Component*> (l)->getBounds());
    return a;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void QaxPanel::paintBackdrop (juce::Graphics& g)
{
    const auto& c = backdrop;
    const auto cream = QaxStyle::text();
    auto label = [&] (const juce::String& s, float x, float y, juce::Justification j = kLeft) { put (c, g, s, labelFont(), x, y, cream, j); };
    auto small = [&] (const juce::String& s, float x, float y, juce::Justification j = kMid) { put (c, g, s, smallFont(), x, y, muted(), j); };

    g.setColour (panel());
    g.fillRoundedRectangle (backdrop.getLocalBounds().toFloat(), 12.0f);

    // ---- header
    put (c, g, juce::String (JucePlugin_Name).toUpperCase(), titleFont(), 520.0f, titleBaseline, goldText(), kMid);
    g.setColour (gold());
    g.fillRect (230.0f, 26.55f, ornamentLeftEnd - 230.0f, 0.9f);
    g.fillRect (ornamentRightStart, 26.55f, 810.0f - ornamentRightStart, 0.9f);
    label ("Preset", 18.0f, 31.0f);
    label ("Zoom", 912.0f, 31.0f);

    // ---- section frames, each with its title set into the top line
    for (const auto& f : { kSource, kClock, kLoop, kStages, kVoices, kNotes, kCc })
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 6.0f, 0.9f);
        g.setColour (panel());
        g.fillRect (f.titleX - 6.0f, f.y - 6.0f, widthOf (f.title, sectionFont()) + 12.0f, 12.0f);
        put (c, g, f.title, sectionFont(), f.titleX, f.y + 4.0f, goldText());
    }

    // ---- flow lines. The source and both feedback paths are added and go into stage 1; each stage into the next; stage 4 back to
    // the feedback knobs; the clock moves the stages; each stage goes to its voice, through the notes allowed, and to its CC.
    line (g, { { 38, 232 }, { 38, 338 } }, true);
    line (g, { { 672, 232 }, { 672, kLinearLine }, { 52, kLinearLine }, { 52, 338 } }, true);
    line (g, { { 752, 232 }, { 752, kNonlinearLine }, { 66, kNonlinearLine }, { 66, 338 } }, true);
    line (g, { { 511, 232 }, { 511, 312 } }, true, { kLinearLine, kNonlinearLine });
    line (g, { { (float) boxMid (3) + kBoxW / 2, kFlowY }, { 789, kFlowY }, { 789, 232 } }, true);
    line (g, { { 78, kFlowY }, { (float) boxLeft (0), kFlowY } }, true);
    for (int i = 0; i < 3; ++i) line (g, { { (float) boxLeft (i) + kBoxW, kFlowY }, { (float) boxLeft (i + 1), kFlowY } }, true);
    for (int i = 0; i < 4; ++i) line (g, { { (float) boxMid (i), 420 }, { (float) boxMid (i), 450 } }, true);
    line (g, { { 796, 548 }, { 782, 548 } }, true);
    line (g, { { 28, 420 }, { 28, 434 }, { 8, 434 }, { 8, 710 }, { 16, 710 } }, true);
    small ("Linear", 250, 246, kLeft);
    small ("Nonlinear: pushes the other way", 250, 264, kLeft);

    // ---- source, clock, feedback
    label ("Source", 32, 94);
    label ("Offset", 342, 203, kMid);
    small ("Keys: with both feedback", 32, 184, kLeft);
    small ("knobs and Offset at zero", 32, 198, kLeft);
    small ("your notes come back.", 32, 212, kLeft);
    label ("Step", 428, 94);
    label ("Restart", 428, 122);
    label ("Order", 428, 150);
    label ("Linear", 672, 170, kMid);
    label ("Nonlinear", 752, 170, kMid);
    small ("stage 4 in, across; what comes back, up", 908, 208);
    small ("dashed: Linear alone", 908, 222);

    // ---- stages
    auto box = [&] (float x, float y, float w, float h)
    {
        g.setColour (panel());
        g.fillRoundedRectangle (x, y, w, h, 6.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 6.0f, 1.1f);
    };
    box (26, 338, 52, 32);
    static const juce::Font plus = font (17.0f);
    put (c, g, "+", plus, 52, 360, goldText(), kMid);
    small ("added", 52, 386);
    for (int i = 0; i < 4; ++i)
    {
        box ((float) boxLeft (i), 314, kBoxW, 80);
        put (c, g, "Stage " + juce::String (i + 1), nameFont(), (float) boxLeft (i) + 30.0f, 334, cream);
    }

    // ---- voices
    label ("On", 36, 482);
    label ("Last", 36, 526);
    label ("32 steps", 36, 540);
    for (int i = 0; i < 4; ++i) put (c, g, "Voice " + juce::String (i + 1), nameFont(), (float) boxLeft (i) + 22.0f, 482, cream);
    label ("Plays", 36, 632);
    small ("each voice steps to the nearest note allowed at the right", 412, 632, kLeft);

    // ---- notes
    label ("Scale", 812, 328);
    label ("Key", 812, 358);
    label ("Notes", 812, 388);
    label ("Lowest", 812, 418);
    label ("Range", 812, 448);
    label ("Notes the voices may play", 910, 488, kMid);
    small ("0 V is the middle of the range,", 910, 610);
    small (minus + "10 V and +10 V are its ends", 910, 624);

    // ---- CC outputs
    for (int i = 0; i < 4; ++i) put (c, g, "Stage " + juce::String (i + 1), nameFont(), (float) ccX (i) + 14.0f, 706, cream);
}

// ================================================================================================ editor

QaxEditor::QaxEditor (QaxProcessor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void QaxEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = QaxProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void QaxEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void QaxEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
