// Every control of Quids Axonanon, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change. Saved
// projects and automation refer to them. If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <quids/Engine.h>

namespace QaxParams
{
    inline constexpr const char* step      = "step";
    inline constexpr const char* restart   = "restart";
    inline constexpr const char* order     = "order";
    inline constexpr const char* source    = "source";
    inline constexpr const char* shape     = "lfoShape";
    inline constexpr const char* rate      = "lfoRate";
    inline constexpr const char* level     = "level";
    inline constexpr const char* offset    = "offset";
    inline constexpr const char* linear    = "linear";
    inline constexpr const char* nonlinear = "nonlinear";
    inline constexpr const char* scale     = "scale";
    inline constexpr const char* key       = "key";
    inline constexpr const char* notes     = "notes";
    inline constexpr const char* lowest    = "lowest";
    inline constexpr const char* range     = "range";
    inline constexpr const char* on[4]       = { "voice1On", "voice2On", "voice3On", "voice4On" };
    inline constexpr const char* octave[4]   = { "voice1Octave", "voice2Octave", "voice3Octave", "voice4Octave" };
    inline constexpr const char* velocity[4] = { "voice1Velocity", "voice2Velocity", "voice3Velocity", "voice4Velocity" };
    inline constexpr const char* channel[4]  = { "voice1Channel", "voice2Channel", "voice3Channel", "voice4Channel" };
    inline constexpr const char* plays     = "plays";
    inline constexpr const char* length    = "length";
    inline constexpr const char* ccOn[4]     = { "cc1On", "cc2On", "cc3On", "cc4On" };
    inline constexpr const char* cc[4]       = { "cc1Number", "cc2Number", "cc3Number", "cc4Number" };
    inline constexpr const char* ccChannel = "ccChannel";
    inline constexpr const char* preset    = "preset";

    inline constexpr int kNumControls = 43;
    inline constexpr int kLowestFrom = 12, kLowestTo = 72;            // C-1 to C4

    extern const juce::StringArray stepNames, restartNames, orderNames, sourceNames, shapeNames, rateNames, keyNames, notesNames, rangeNames,
                                   playsNames, presetNames;
    juce::StringArray scaleNames();                                   // the 28 scales; Chromatic, the last, is the off position

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Reads every control the engine uses, without looking anything up by name while audio runs.
    class Reader
    {
    public:
        explicit Reader (juce::AudioProcessorValueTreeState&);
        quids::Settings read() const;
    private:
        enum { iStep, iRestart, iOrder, iSource, iShape, iRate, iLevel, iOffset, iLinear, iNonlinear, iScale, iKey, iNotes, iLowest, iRange,
               iOn, iOctave = iOn + 4, iVelocity = iOctave + 4, iChannel = iVelocity + 4, iPlays = iChannel + 4, iLength,
               iCcOn, iCc = iCcOn + 4, iCcChannel = iCc + 4, kNum };
        int get (int i) const { return juce::roundToInt (v[i]->load()); }
        bool is (int i) const { return v[i]->load() >= 0.5f; }
        std::atomic<float>* v[kNum] {};
    };

    // Moves the controls to these settings (a preset). A control that already has its value is not touched.
    void write (juce::AudioProcessorValueTreeState&, const quids::Settings&);

    juce::String noteName (int pitch);      // "C2" = 48, as Logic writes it
}
