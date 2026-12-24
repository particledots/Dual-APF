// Every control of DUAL-APF, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. If something must be added one day, add it at the END with ParameterID
// version 2 (and new menu entries nowhere: a longer menu changes what saved automation means).
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace DaParams
{
    inline constexpr const char* routing   = "routing";      // Channel 1 / Parallel / Series / Mono to stereo / Stereo
    inline constexpr const char* phase1    = "phase1";
    inline constexpr const char* poles1    = "poles1";       // 1-pole / 2-pole
    inline constexpr const char* cv1Source = "cv1Source";    // Off / LFO 1 / LFO 2 / Side chain
    inline constexpr const char* cv1Amount = "cv1Amount";
    inline constexpr const char* phase2    = "phase2";
    inline constexpr const char* cv2Source = "cv2Source";
    inline constexpr const char* cv2Amount = "cv2Amount";
    inline constexpr const char* keys      = "keys";
    inline constexpr const char* glide     = "glide";
    inline constexpr const char* lfo1Rate  = "lfo1Rate";
    inline constexpr const char* lfo1Shape = "lfo1Shape";
    inline constexpr const char* lfo1Sync  = "lfo1Sync";
    inline constexpr const char* lfo2Rate  = "lfo2Rate";
    inline constexpr const char* lfo2Shape = "lfo2Shape";
    inline constexpr const char* lfo2Sync  = "lfo2Sync";
    inline constexpr const char* mix       = "mix";
    inline constexpr const char* level     = "level";

    inline constexpr int kNumControls = 18;

    // The texts Logic shows (and the panel).
    juce::String phaseText (float v);
    juce::String glideText (float v);
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String levelText (float v);
    juce::String lfoRateText (float v, bool sync);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
