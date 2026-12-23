#include "Parameters.h"
#include <quids/Presets.h>
#include <quids/Scales.h>

namespace QaxParams
{
const juce::StringArray stepNames     { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const juce::StringArray restartNames  { "Off", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
const juce::StringArray orderNames    { "Module", "Classic" };
const juce::StringArray sourceNames   { "LFO", "Keys", "LFO + keys", "Random" };
const juce::StringArray shapeNames    { "Sine", "Triangle", "Saw up", "Saw down", "Square" };
const juce::StringArray rateNames     { "1/4", "1/2", "1 bar", "2 bars", "3 bars", "4 bars", "5 bars", "6 bars", "8 bars", "12 bars", "16 bars", "32 bars" };
const juce::StringArray keyNames      { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray notesNames    { "Whole scale", "Triad", "Seventh" };
const juce::StringArray rangeNames    { "1 octave", "2 octaves", "3 octaves", "4 octaves", "5 octaves", "6 octaves" };
const juce::StringArray playsNames    { "When the note changes", "On each turn", "On every step" };
const juce::StringArray presetNames   { "Init", "Plain Canon", "Slow Tide", "Falling Echo", "Soft Fold", "Glass Turns", "Low Loop", "Classic Drift",
                                        "Under Your Hand", "Five Bar Wheel", "Dice Canon", "Standing Wave", "Giant Axon" };

juce::StringArray scaleNames()
{
    juce::StringArray a;
    for (const auto& s : quids::scales::kScales) a.add (s.name);
    return a;
}
juce::String noteName (int pitch) { return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3); }

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

static void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
{
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
}
static void addBool (Layout& l, const juce::String& id, const juce::String& name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
}
static void addInt (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def, const juce::String& unit = {})
{
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                      juce::AudioParameterIntAttributes().withLabel (unit)));
}
// A MIDI note, shown by its name ("D#2") in Logic's automation too.
static void addNote (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def)
{
    auto toText = [] (int v, int) { return noteName (v); };
    auto toValue = [lo, hi] (const juce::String& t)
    {
        for (int i = lo; i <= hi; ++i) if (noteName (i).equalsIgnoreCase (t.trim())) return i;
        return juce::jlimit (lo, hi, t.getIntValue());
    };
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                      juce::AudioParameterIntAttributes().withStringFromValueFunction (toText).withValueFromStringFunction (toValue)));
}

Layout createLayout()
{
    const quids::Settings d;
    Layout l;
    addChoice (l, step, "Step", stepNames, d.step);
    addChoice (l, restart, "Restart", restartNames, d.restart);
    addChoice (l, order, "Order", orderNames, d.order);
    addChoice (l, source, "Source", sourceNames, d.source);
    addChoice (l, shape, "LFO shape", shapeNames, d.shape);
    addChoice (l, rate, "LFO rate", rateNames, d.rate);
    addInt (l, level, "Level", 0, 100, d.level, "%");
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { offset, 1 }, "Offset", juce::NormalisableRange<float> (-5.0f, 5.0f, 0.1f),
                                                        (float) d.offset / 10.0f, juce::AudioParameterFloatAttributes().withLabel ("V")));
    addInt (l, linear, "Linear", 0, 100, d.linear, "%");
    addInt (l, nonlinear, "Nonlinear", 0, 100, d.nonlinear, "%");
    addChoice (l, scale, "Scale", scaleNames(), d.scale);
    addChoice (l, key, "Key", keyNames, d.key);
    addChoice (l, notes, "Notes", notesNames, d.notes);
    addNote (l, lowest, "Lowest note", kLowestFrom, kLowestTo, d.lowest);
    addChoice (l, range, "Range", rangeNames, d.range - 1);
    auto voice = [] (int i, const char* what) { return "Voice " + juce::String (i + 1) + " " + what; };
    auto stage = [] (int i, const char* what) { return "Stage " + juce::String (i + 1) + " " + what; };
    for (int i = 0; i < 4; ++i) addBool (l, on[i], voice (i, "on"), d.on[i]);
    for (int i = 0; i < 4; ++i) addInt (l, octave[i], voice (i, "octave"), -3, 3, d.octave[i]);
    for (int i = 0; i < 4; ++i) addInt (l, velocity[i], voice (i, "velocity"), 1, 127, d.velocity[i]);
    for (int i = 0; i < 4; ++i) addInt (l, channel[i], voice (i, "channel"), 1, 16, d.channel[i]);
    addChoice (l, plays, "Plays", playsNames, d.plays);
    addInt (l, length, "Length", 5, 100, d.lengthPercent, "%");
    for (int i = 0; i < 4; ++i) addBool (l, ccOn[i], stage (i, "CC on"), d.ccOn[i]);
    for (int i = 0; i < 4; ++i) addInt (l, cc[i], stage (i, "CC number"), 0, 31, d.cc[i]);
    addInt (l, ccChannel, "CC channel", 1, 16, d.ccChannel);
    // "Meta": it moves other controls. Apple's validator insists that such a control says so.
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preset, 1 }, "Preset", presetNames, 0,
                                                         juce::AudioParameterChoiceAttributes().withMeta (true)));
    return l;
}

Reader::Reader (juce::AudioProcessorValueTreeState& a)
{
    auto at = [&] (int i, const juce::String& id) { v[i] = a.getRawParameterValue (id); jassert (v[i] != nullptr); };
    at (iStep, step); at (iRestart, restart); at (iOrder, order); at (iSource, source); at (iShape, shape); at (iRate, rate); at (iLevel, level); at (iOffset, offset);
    at (iLinear, linear); at (iNonlinear, nonlinear); at (iScale, scale); at (iKey, key); at (iNotes, notes); at (iLowest, lowest); at (iRange, range);
    for (int i = 0; i < 4; ++i)
    {
        at (iOn + i, on[i]); at (iOctave + i, octave[i]); at (iVelocity + i, velocity[i]); at (iChannel + i, channel[i]);
        at (iCcOn + i, ccOn[i]); at (iCc + i, cc[i]);
    }
    at (iPlays, plays); at (iLength, length); at (iCcChannel, ccChannel);
}

quids::Settings Reader::read() const
{
    quids::Settings s;
    s.step = get (iStep); s.restart = get (iRestart); s.order = get (iOrder);
    s.source = get (iSource); s.shape = get (iShape); s.rate = get (iRate); s.level = get (iLevel);
    s.offset = juce::roundToInt (v[iOffset]->load() * 10.0f);              // whole tenths of a volt: the engine counts in whole numbers
    s.linear = get (iLinear); s.nonlinear = get (iNonlinear);
    s.scale = get (iScale); s.key = get (iKey); s.notes = get (iNotes); s.lowest = get (iLowest); s.range = get (iRange) + 1;
    for (int i = 0; i < 4; ++i)
    {
        s.on[i] = is (iOn + i); s.octave[i] = get (iOctave + i); s.velocity[i] = get (iVelocity + i); s.channel[i] = get (iChannel + i);
        s.ccOn[i] = is (iCcOn + i); s.cc[i] = get (iCc + i);
    }
    s.plays = get (iPlays); s.lengthPercent = get (iLength); s.ccChannel = get (iCcChannel);
    return s;
}

void write (juce::AudioProcessorValueTreeState& a, const quids::Settings& s)
{
    auto move = [&a] (const juce::String& id, double value)
    {
        auto* p = a.getParameter (id);
        if (p == nullptr || std::abs ((double) p->convertFrom0to1 (p->getValue()) - value) < 0.01) return;      // the finest control moves in steps of 0.1
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    };
    move (step, s.step); move (restart, s.restart); move (order, s.order);
    move (source, s.source); move (shape, s.shape); move (rate, s.rate); move (level, s.level); move (offset, s.offset / 10.0);
    move (linear, s.linear); move (nonlinear, s.nonlinear);
    move (scale, s.scale); move (key, s.key); move (notes, s.notes); move (lowest, s.lowest); move (range, s.range - 1);
    for (int i = 0; i < 4; ++i)
    {
        move (on[i], s.on[i] ? 1 : 0); move (octave[i], s.octave[i]); move (velocity[i], s.velocity[i]); move (channel[i], s.channel[i]);
        move (ccOn[i], s.ccOn[i] ? 1 : 0); move (cc[i], s.cc[i]);
    }
    move (plays, s.plays); move (length, s.lengthPercent); move (ccChannel, s.ccChannel);
}
}
