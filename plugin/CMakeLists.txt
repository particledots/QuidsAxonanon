# The Quids Axonanon plugin wrapper: what Logic sees (an AU MIDI effect, type aumi), the controls and the panel.
# The loop, the clock, the notes and the CC live in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved projects'
# plugins by them). Plugin code Quax: not used by any other particledots plugin (checked in the repos, 2026-12-22).

juce_add_plugin(QuidsAxonanon
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.quidsaxonanon
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Quax
    FORMATS                     AU VST3
    PRODUCT_NAME                "QuidsAxonanon"
    PLUGIN_NAME                 "${QAX_DISPLAY_NAME}"
    DESCRIPTION                 "Four-voice chaotic canon, notes and CC (inspired by the Nonlinearcircuits Squid Axon; not affiliated)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(QuidsAxonanon PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(QuidsAxonanon PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(QuidsAxonanon
    PRIVATE
        qax_engine
        QaxFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
