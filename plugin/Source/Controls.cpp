#include "Controls.h"
#include <QaxFontData.h>

using namespace QaxStyle;

// ------------------------------------------------------------------------------------------------ fonts (as Anamnesis)

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (QaxFontData::SpaceGroteskRegular_ttf, QaxFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (QaxFontData::SpaceGroteskMedium_ttf, QaxFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (QaxFontData::MarcellusRegular_ttf, QaxFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font QaxStyle::font (float size, bool medium, float spacing) { return make (medium ? faces().medium : faces().regular, size, spacing); }
juce::Font QaxStyle::titleFont() { return make (faces().title, titleSize, 3.0f); }

namespace QaxDraw
{
    std::vector<Drawn>* recorder = nullptr;

    void put (const juce::Component& c, juce::Graphics& g, const juce::String& s, const juce::Font& f, float x, float y, juce::Colour colour,
              juce::Justification just)
    {
        textIn (g, s, f, x, y, colour, just);
        if (recorder == nullptr || s.isEmpty()) return;
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.0f, 0.0f);
        const auto ink = ga.getBoundingBox (0, -1, true);
        const float w = ink.getWidth();
        const float left = just == juce::Justification::centredLeft ? x : (just == juce::Justification::centredRight ? x - w : x - w * 0.5f);
        const float cap = f.getHeight() * 0.56f;                  // the height of the capitals
        juce::Rectangle<float> r (left, y - cap, w, cap + 1.0f);
        if (c.getParentComponent() != nullptr) r = r.translated ((float) c.getX(), (float) c.getY());
        recorder->push_back ({ s, r, c.getName() });
    }

    void lampFor (const juce::Component& c, juce::Graphics& g, float cx, float cy, bool lit, float r)
    {
        if (c.isEnabled()) { drawLamp (g, cx, cy, lit, r); return; }
        if (lit)
        {
            g.setColour (shade (c, lamp().withAlpha (0.22f)));
            g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (shade (c, lamp()));
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            g.setColour (shade (c, muted()));
            g.drawEllipse (cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.9f);
        }
    }

    const juce::Font& sectionFont() { static const juce::Font f = font (11.0f, false, 1.5f); return f; }
    const juce::Font& labelFont()   { static const juce::Font f = font (10.5f); return f; }
    const juce::Font& smallFont()   { static const juce::Font f = font (10.0f); return f; }
    const juce::Font& tinyFont()    { static const juce::Font f = font (9.5f); return f; }
    const juce::Font& nameFont()    { static const juce::Font f = font (11.5f); return f; }
    const juce::Font& bigFont()     { static const juce::Font f = font (12.0f); return f; }
    const juce::Font& noteFont()    { static const juce::Font f = font (15.0f); return f; }
}

// ------------------------------------------------------------------------------------------------ look

QaxLookAndFeel::QaxLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void QaxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float ring = (float) juce::jmin (w, h) * 0.5f - (float) QaxKnob::kRim - 0.5f, r = ring - QaxKnob::kGap;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, ring, ring, 0.0f, start, end, true);
    g.setColour (QaxDraw::shade (slider, gold()));
    g.strokePath (arc, juce::PathStrokeType (1.4f));
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (QaxDraw::shade (slider, fill));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (QaxDraw::shade (slider, line));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (r, skirt(), skirtLine(), 1.0f);
    disc (r * 0.68f, cap(), capLine(), 0.8f);

    const float a = start + pos * (end - start), sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 0.15f * r * sx, c.y + 0.15f * r * sy);
    p.lineTo (c.x + 0.62f * r * sx, c.y + 0.62f * r * sy);
    g.setColour (QaxDraw::shade (slider, pointer()));
    g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void QaxLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (QaxDraw::shade (box, menu()));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (QaxDraw::shade (box, skirtLine()));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path chevron;
    const float cx = (float) w - 10.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
    chevron.lineTo (cx, cy + 2.0f);
    chevron.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (QaxDraw::shade (box, gold()));
    g.strokePath (chevron, juce::PathStrokeType (1.2f));
}

void QaxLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setFont (QaxDraw::labelFont());
}

// The text of a menu, on the same baseline as every other text of the panel.
void QaxLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent());
    if (box == nullptr) { LookAndFeel_V4::drawLabel (g, label); return; }
    QaxDraw::put (*box, g, QaxMenu::shortName (label.getText()), QaxDraw::labelFont(), 8.0f, (float) label.getHeight() * 0.5f + 4.0f,
                  QaxDraw::shade (*box, text()));
}

// ------------------------------------------------------------------------------------------------ knob, menu

QaxKnob::QaxKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, double middle)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (middle > 0.0)                                                                    // the attachment has set the ordinary range by now
    {
        juce::NormalisableRange<double> feel (getMinimum(), getMaximum(), getInterval());
        feel.setSkewForCentre (middle);
        setNormalisableRange (feel);
    }
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));     // double-click: back to default
}

QaxMenu::QaxMenu (juce::RangedAudioParameter& p, const juce::StringArray& items)
    : param (p), lowest (p.getNormalisableRange().start),
      attachment (p, [this] (float v) { setSelectedItemIndex (juce::roundToInt (v - lowest), juce::dontSendNotification); }, nullptr)
{
    addItemList (items, 1);
    onChange = [this] { if (getSelectedItemIndex() >= 0) attachment.setValueAsCompleteGesture (lowest + (float) getSelectedItemIndex()); };
    attachment.sendInitialUpdate();
}

juce::String QaxMenu::shortName (const juce::String& s)
{
    if (s.startsWith ("Octatonic")) return s.contains ("Whole-Half") ? "Octatonic W-H" : "Octatonic H-W";
    return s.upToFirstOccurrenceOf (" (", false, false);
}

void QaxMenu::rename (const juce::StringArray& items)
{
    const int now = getSelectedItemIndex();
    for (int i = 0; i < items.size(); ++i) changeItemText (i + 1, items[i]);
    setSelectedItemIndex (-1, juce::dontSendNotification);
    setSelectedItemIndex (now, juce::dontSendNotification);
}

void QaxPresetMenu::showPopup()
{
    juce::PopupMenu m;
    for (int i = 0; i < getNumItems(); ++i) m.addItem (i + 1, getItemText (i), true, i == getSelectedItemIndex());
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId())
                         .withInitiallySelectedItem (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                     [safe = juce::Component::SafePointer<QaxPresetMenu> (this)] (int result)
                     {
                         if (safe == nullptr) return;
                         safe->hidePopup();
                         if (result > 0) safe->chosen (result - 1);
                     });
}

void QaxPresetMenu::chosen (int i)
{
    if (i != getSelectedItemIndex()) setSelectedItemIndex (i, juce::sendNotificationSync);
    else if (onSameAgain) onSameAgain();
}

// ------------------------------------------------------------------------------------------------ lamps

QaxLamp::QaxLamp (juce::RangedAudioParameter& p, float r)
    : radius (r), attachment (p, [this] (float x) { if ((x >= 0.5f) != lit) { lit = x >= 0.5f; repaint(); } }, nullptr)
{
    attachment.sendInitialUpdate();
}
void QaxLamp::paint (juce::Graphics& g) { QaxDraw::lampFor (*this, g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, lit, radius); }
void QaxLamp::mouseDown (const juce::MouseEvent&) { if (isEnabled()) attachment.setValueAsCompleteGesture (lit ? 0.0f : 1.0f); }

QaxIndicator::QaxIndicator (std::function<bool()> s, float r) : source (std::move (s)), radius (r)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool QaxIndicator::look()
{
    const bool now = source();
    if (now == lit) return false;
    lit = now;
    repaint();
    return true;
}
void QaxIndicator::paint (juce::Graphics& g) { drawLamp (g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, lit, radius); }

// ------------------------------------------------------------------------------------------------ number

namespace
{
    float anchor (const juce::Component& c, juce::Justification j)
    {
        return j == juce::Justification::centredLeft ? 0.0f : (j == juce::Justification::centredRight ? (float) c.getWidth() : (float) c.getWidth() * 0.5f);
    }
}

QaxNumber::QaxNumber (juce::RangedAudioParameter& p, juce::Justification j, std::function<juce::String (int)> t)
    : param (p), just (j), toText (std::move (t)), attachment (p, [this] (float v) { value = juce::roundToInt (v); repaint(); }, nullptr)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    attachment.sendInitialUpdate();
}
void QaxNumber::paint (juce::Graphics& g)
{
    QaxDraw::put (*this, g, toText ? toText (value) : juce::String (value), QaxDraw::labelFont(), anchor (*this, just), (float) getHeight() * 0.5f + 4.0f,
                  QaxDraw::shade (*this, muted()), just);
}
void QaxNumber::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    dragging = true;
    dragFrom = value;
    attachment.beginGesture();
}
void QaxNumber::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto& r = param.getNormalisableRange();
    const float to = juce::jlimit (r.start, r.end, (float) (dragFrom + juce::roundToInt ((e.mouseDownPosition.y - e.position.y) / pixelsPerStep)));
    if (juce::roundToInt (to) != value) attachment.setValueAsPartOfGesture (to);
}
void QaxNumber::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    attachment.endGesture();
}
void QaxNumber::mouseDoubleClick (const juce::MouseEvent&)
{
    if (isEnabled()) attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}

// ------------------------------------------------------------------------------------------------ pictures

namespace
{
    // A dark field with a thin border, as in the draft.
    juce::Rectangle<float> field (const juce::Component& c, juce::Graphics& g)
    {
        const auto r = c.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (QaxDraw::shade (c, menu()));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (QaxDraw::shade (c, skirtLine()));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        return r;
    }
    void dotAt (juce::Graphics& g, float x, float y, float r)
    {
        g.setColour (lamp());
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
    }
    float toVolts (quids::Volt v) { return (float) ((double) v / (double) quids::kVolt); }
}

QaxSourceScope::QaxSourceScope (QaxProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }

bool QaxSourceScope::look()
{
    const auto s = proc.getReader().read();
    const auto& d = proc.getDisplay();
    const bool showDot = d.running.load() && d.enters.load();
    const float v = showDot ? d.input.load() : 0.0f, k = showDot ? d.key.load() : 0.0f, at = showDot ? d.lfoPlace.load() : 0.0f;
    const int n = showDot ? d.entry.load() : 0;
    const bool same = ! first && s.source == now.source && s.shape == now.shape && s.level == now.level && s.offset == now.offset && showDot == dot
                      && juce::approximatelyEqual (v, volts) && juce::approximatelyEqual (k, key) && juce::approximatelyEqual (at, place) && n == entry;
    if (same) return false;
    now = s; first = false; dot = showDot; volts = v; key = k; place = at; entry = n;
    repaint();
    return true;
}

void QaxSourceScope::paint (juce::Graphics& g)
{
    const auto r = field (*this, g);
    const float x0 = r.getX() + 6.0f, w = r.getWidth() - 12.0f, mid = r.getCentreY(), half = r.getHeight() * 0.5f - 4.0f;
    auto y = [&] (float v) { return mid - juce::jlimit (-10.0f, 10.0f, v) / 10.0f * half; };
    g.setColour (skirtLine());
    g.fillRect (r.getX() + 4.0f, mid - 0.5f, r.getWidth() - 8.0f, 1.0f);
    juce::Path p;
    float x = x0;
    if (now.usesLfo())
    {
        const int n = 96;
        for (int i = 0; i <= n; ++i)
        {
            const float v = toVolts (quids::lfoVolts (now, juce::jmin (i, n - 1) * 2 + (i == n ? 1 : 0), 2 * n)) + key;
            if (i == 0) p.startNewSubPath (x0, y (v)); else p.lineTo (x0 + w * (float) i / (float) n, y (v));
        }
        x = x0 + w * place;
    }
    else if (now.source == quids::sourceRandom)
    {
        const int n = 16, from = entry - entry % n;
        for (int i = 0; i < n; ++i)
        {
            const float v = toVolts (quids::randomAt (from + i) * 5 * now.level / 100) + (float) now.offset / 10.0f;
            const float a = x0 + w * (float) i / (float) n, b = x0 + w * (float) (i + 1) / (float) n;
            if (i == 0) p.startNewSubPath (a, y (v)); else p.lineTo (a, y (v));
            p.lineTo (b, y (v));
        }
        x = x0 + w * ((float) (entry % n) + 0.5f) / (float) n;
    }
    else if (dot)
    {
        p.startNewSubPath (x0, y (volts));
        p.lineTo (x0 + w, y (volts));
        x = x0 + w * 0.5f;
    }
    g.setColour (text().withAlpha (0.85f));
    g.strokePath (p, juce::PathStrokeType (1.2f));
    if (dot) dotAt (g, x, y (volts), 3.2f);
}

QaxLoopGraph::QaxLoopGraph (QaxProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }

float QaxLoopGraph::back (float x) const
{
    const auto v = (quids::Volt) std::llround ((double) x * (double) quids::kVolt);
    return toVolts (v * linear / 100 + quids::push (v, nonlinear));
}

bool QaxLoopGraph::look()
{
    const auto s = proc.getReader().read();
    const auto& d = proc.getDisplay();
    const bool showDot = d.running.load() && (d.filled.load() & 8) != 0;
    const float v = showDot ? d.volts[3].load() : 0.0f;
    if (s.linear == linear && s.nonlinear == nonlinear && showDot == dot && juce::approximatelyEqual (v, volts)) return false;
    linear = s.linear; nonlinear = s.nonlinear; dot = showDot; volts = v;
    repaint();
    return true;
}

void QaxLoopGraph::paint (juce::Graphics& g)
{
    const auto r = field (*this, g);
    const float cx = r.getCentreX(), cy = r.getCentreY(), hx = r.getWidth() * 0.5f - 8.0f, hy = r.getHeight() * 0.5f - 8.0f;
    auto x = [&] (float v) { return cx + v / 10.0f * hx; };
    auto y = [&] (float v) { return cy - juce::jlimit (-10.0f, 10.0f, v) / 10.0f * hy; };
    g.setColour (skirtLine());
    g.fillRect (r.getX() + 6.0f, cy - 0.5f, r.getWidth() - 12.0f, 1.0f);
    g.fillRect (cx - 0.5f, r.getY() + 6.0f, 1.0f, r.getHeight() - 12.0f);
    const float dash[] = { 3.0f, 3.0f };
    g.setColour (muted().withAlpha (0.7f));
    g.drawDashedLine ({ x (-10.0f), y (-(float) linear / 10.0f), x (10.0f), y ((float) linear / 10.0f) }, dash, 2, 1.0f);
    juce::Path p;
    for (int i = -50; i <= 50; ++i)
    {
        const float v = (float) i / 5.0f;
        if (i == -50) p.startNewSubPath (x (v), y (back (v))); else p.lineTo (x (v), y (back (v)));
    }
    g.setColour (text());
    g.strokePath (p, juce::PathStrokeType (1.4f));
    if (dot) dotAt (g, x (volts), y (back (volts)), 3.4f);
}

QaxBar::QaxBar (QaxProcessor& p, int s) : proc (p), stage (s) { setInterceptsMouseClicks (false, false); look(); }
bool QaxBar::look()
{
    const auto& d = proc.getDisplay();
    const int now = d.running.load() && ((d.filled.load() >> stage) & 1) != 0 ? juce::roundToInt (d.volts[stage].load() * 100.0f) : 0;
    if (now == shown) return false;
    shown = now;
    repaint();
    return true;
}
void QaxBar::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), mid = w * 0.5f, cy = (float) getHeight() * 0.5f;
    const juce::Rectangle<float> r (0.5f, cy - 2.5f, w - 1.0f, 5.0f);
    g.setColour (QaxDraw::shade (*this, skirt()));
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (QaxDraw::shade (*this, skirtLine()));
    g.drawRoundedRectangle (r, 2.5f, 1.0f);
    const float x = mid + (float) shown / 1000.0f * (mid - 1.0f);
    g.setColour (QaxDraw::shade (*this, text()));
    g.fillRect (juce::jmin (mid, x), cy - 1.7f, std::abs (x - mid), 3.4f);
    g.setColour (QaxDraw::shade (*this, gold()));
    g.fillRect (mid - 0.45f, cy - 5.5f, 0.9f, 11.0f);
}

QaxProgress::QaxProgress (QaxProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }
bool QaxProgress::look()
{
    const auto& d = proc.getDisplay();
    const float now = d.running.load() ? d.throughStretch.load() : 0.0f;
    if (juce::approximatelyEqual (now, shown)) return false;
    shown = now;
    repaint();
    return true;
}
void QaxProgress::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth() - 1.0f, 5.0f);
    g.setColour (skirt());
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (skirtLine());
    g.drawRoundedRectangle (r, 2.5f, 1.0f);
    g.setColour (text());
    g.fillRect (r.getX(), r.getCentreY() - 1.7f, r.getWidth() * shown, 3.4f);
}

QaxHistory::QaxHistory (QaxProcessor& p, int v) : proc (p), voice (v) { setInterceptsMouseClicks (false, false); look(); }
bool QaxHistory::look()
{
    const auto s = proc.getReader().read();
    const auto& d = proc.getDisplay();
    const unsigned n = d.count.load();
    const int lo = s.lowest + 12 * s.octave[voice], wide = 12 * s.range, last = n == 0 ? -1 : d.history[voice][(n - 1) % QaxDisplay::kHistory].load();
    const bool now = d.running.load();
    if (n == seen && lo == low && wide == span && last == newest && now == run) return false;
    seen = n; low = lo; span = wide; newest = last; run = now;
    repaint();
    return true;
}
void QaxHistory::paint (juce::Graphics& g)
{
    field (*this, g);
    const int have = (int) juce::jmin ((unsigned) kSteps, seen);
    const auto& d = proc.getDisplay();
    auto at = [&] (int i) { return (int) d.history[voice][(seen - (unsigned) (have - i)) % QaxDisplay::kHistory].load(); };
    const float w = ((float) getWidth() - 10.0f) / (float) kSteps, x0 = 5.0f + w * (float) (kSteps - have), h = (float) getHeight() - 12.0f;
    for (int i = 0; i < have;)
    {
        const int pitch = at (i);
        int j = i;
        while (j < have && at (j) == pitch) ++j;
        if (pitch >= 0)
        {
            const float y = (float) getHeight() - 6.0f - juce::jlimit (0.0f, 1.0f, (float) (pitch - low) / (float) span) * h;
            g.setColour (QaxDraw::shade (*this, j == have && run ? lamp() : text().withAlpha (0.75f)));
            g.fillRoundedRectangle (x0 + (float) i * w, y - 1.5f, juce::jmax (2.0f, (float) (j - i) * w - 1.0f), 3.0f, 1.0f);
        }
        i = j;
    }
}

QaxKeyboard::QaxKeyboard (QaxProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }
bool QaxKeyboard::look()
{
    const auto s = proc.getReader().read();
    const unsigned fromKey = quids::allowedNotes (s.scale, s.notes);
    unsigned now = 0;
    for (int i = 0; i < 12; ++i) if ((fromKey >> i) & 1u) now |= 1u << ((i + s.key) % 12);
    if (now == shown) return false;
    shown = now;
    repaint();
    return true;
}
void QaxKeyboard::paint (juce::Graphics& g)
{
    static constexpr int white[7] = { 0, 2, 4, 5, 7, 9, 11 }, black[5] = { 1, 3, 6, 8, 10 }, after[5] = { 0, 1, 3, 4, 5 };
    auto key = [&] (juce::Rectangle<float> r, float corner, juce::Colour fill, float lampY, int note)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, corner);
        g.setColour (gold());
        g.drawRoundedRectangle (r, corner, 0.9f);
        drawLamp (g, r.getCentreX(), lampY, ((shown >> note) & 1u) != 0, 3.6f);
    };
    for (int i = 0; i < 7; ++i) key ({ 1.0f + 27.0f * (float) i, 1.0f, 25.0f, 86.0f }, 3.0f, skirt(), 75.0f, white[i]);
    for (int i = 0; i < 5; ++i) key ({ 1.0f + 27.0f * (float) (after[i] + 1) - 10.0f, 1.0f, 18.0f, 52.0f }, 2.5f, panel(), 41.0f, black[i]);
}

// ------------------------------------------------------------------------------------------------ texts

QaxWord::QaxWord (juce::String s, const juce::Font& f, juce::Colour c, juce::Justification j) : text (std::move (s)), font (f), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
}
void QaxWord::paint (juce::Graphics& g) { QaxDraw::put (*this, g, text, font, anchor (*this, just), (float) getHeight() - 4.0f, QaxDraw::shade (*this, colour), just); }

QaxText::QaxText (std::function<juce::String()> s, const juce::Font& f, juce::Colour c, juce::Justification j)
    : source (std::move (s)), font (f), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool QaxText::look()
{
    const auto now = source();
    if (now == text) return false;
    text = now;
    repaint();
    return true;
}
void QaxText::paint (juce::Graphics& g) { QaxDraw::put (*this, g, text, font, anchor (*this, just), (float) getHeight() - 4.0f, QaxDraw::shade (*this, colour), just); }
