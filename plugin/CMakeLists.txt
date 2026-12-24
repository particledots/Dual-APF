# The DUAL-APF plugin wrapper: what Logic sees (AU, and VST3), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change
# (Logic finds saved projects' plugins by them). Plugin code Dapf is used by no other particledots plugin
# (checked against the codes in every public particledots repository, 2026-12-24).

juce_add_plugin(DualApf
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.dualapf
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Dapf
    FORMATS                     AU VST3
    PRODUCT_NAME                "DualApf"
    PLUGIN_NAME                 "DUAL-APF"
    DESCRIPTION                 "Two all-pass filters: phase shifter and stereo width (inspired by the Instruo dapf; not affiliated)"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Modulation
    # A MIDI-controlled effect: Logic lists it in Audio FX slots (Audio Units > particledots) and in the instrument slot
    # (AU MIDI-controlled Effects > particledots), as with Resona 0-47, Hashigo LPF, MODUQUAD and PEDWAR.
    AU_MAIN_TYPE                kAudioUnitType_MusicEffect
)

target_sources(DualApf PRIVATE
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

target_compile_definitions(DualApf PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DualApf
    PRIVATE
        dualapf_engine
        DualApfFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
