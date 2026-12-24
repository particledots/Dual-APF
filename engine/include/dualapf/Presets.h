// DUAL-APF engine: the factory presets (Logic's preset menu and the panel's). Plain C++17, no plugin code.
//
// A preset starts from the first-load settings and changes what it needs; it sets every control. Each preset's Level is
// set so that it comes out as loud as the test material goes in, within 1 dB, averaged over pink noise, a drum loop and a
// bass line (Hashigo LPF's method and material). The engine test measures this on every build ("--match" prints the Level
// that would match).
//
// The first four after Init are the manual's four patches. Its two LFOs (sine into channel 1, triangle into channel 2) are
// LFO 1 and LFO 2. The manual patches have no dry sound; Mono Phase-Shifting gets half dry here, because one all-pass
// filter alone can hardly be heard.

#pragma once
#include "Params.h"

namespace da
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* shortName;     // the panel's menu pill
        const char* line1;         // the panel's three lines about it
        const char* line2;
        const char* line3;
    };

    inline constexpr int kNumPresets = 10;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",                          "INIT",           "Both filters in series, half dry:", "two notches moving at their",      "own speeds." },
        { "Mono Phase-Shifting",           "MONO",           "Manual patch 1: channel 1 and",     "a sine LFO. Half dry added, so",   "you hear one notch." },
        { "Serial Mono Phase-Shifting",    "SERIAL MONO",    "Manual patch 2: both filters",      "side by side, added. No dry:",     "they cut each other." },
        { "Mono to Stereo Phase-Shifting", "MONO TO STEREO", "Manual patch 3: one sound,",        "channel 1 left, 2 right.",         "Width, best on phones." },
        { "Stereo Phase-Shifting",         "STEREO",         "Manual patch 4: left through",      "channel 1, right through 2.",      "No dry: a moving width." },
        { "Doppler",                       "DOPPLER",        "Fast sine on both, no dry:",        "a pitch wobble, not a",            "phaser." },
        { "Still Width",                   "STILL WIDTH",    "Nothing moves, no dry: the",        "two sides turn the phase",         "differently." },
        { "Bar Sweep",                     "BAR SWEEP",      "LFO 1, a triangle one bar",         "long, moves both filters",         "together. Half dry." },
        { "Random Drift",                  "RANDOM DRIFT",   "Left and right each drift",         "at random. Half dry.",             "" },
        { "Keyed Notches",                 "KEYED NOTCHES",  "Play notes: the lower notch",       "sits on the note played,",         "the other far above it." },
    };

    // Each preset's Level (dB), from level matching (Init keeps the first-load +2 dB).
    inline constexpr float kLevelDb[kNumPresets] = { 2.0f, 0.7f, 2.1f, 0.0f, 0.0f, 0.0f, 0.0f, 1.3f, 0.7f, 1.3f };

    // The Rate knob position that picks a synced length (kDivisionNames), in the middle of its step; and for a rate in Hz.
    inline float divisionKnob (int index) { return ((float) index + 0.5f) / (float) kNumDivisions; }
    inline float rateKnob (float hz) { return std::log (hz / 0.01f) / std::log (2000.0f); }

    // Two equal 2-pole filters in series with half dry cut at 0.41421 and 2.41421 times their centre. Keyed Notches puts
    // the lower one on the note.
    inline constexpr float kLowerNotch = 0.41421356f;

    // The settings without the matched Level (used by the level matching).
    inline Params presetBase (int index)
    {
        Params p;
        auto phases = [&p] (float hz1, float hz2) { p.phase[0] = phaseKnobFor (hz1); p.phase[1] = phaseKnobFor (hz2); };
        auto cv = [&p] (int s1, float a1, int s2, float a2) { p.cvSource[0] = s1; p.cvAmount[0] = a1; p.cvSource[1] = s2; p.cvAmount[1] = a2; };
        auto rates = [&p] (float hz1, float hz2) { p.lfoRate[0] = rateKnob (hz1); p.lfoRate[1] = rateKnob (hz2); };
        switch (std::clamp (index, 0, kNumPresets - 1))
        {
            case 1:
                p.routing = RouteCh1; phases (800.0f, 1425.0f); cv (CvLfo1, 0.38f, CvOff, 0.0f); rates (0.30f, 0.17f);
                break;
            case 2:                                       // no notch until the filters are 2.5 octaves apart: they start 3.6 apart
                p.routing = RouteParallel; phases (220.0f, 2700.0f); cv (CvLfo1, 0.24f, CvLfo2, 0.24f); rates (0.21f, 0.13f);
                p.mix = 1.0f;
                break;
            case 3:
                p.routing = RouteMonoToStereo; phases (400.0f, 1200.0f); cv (CvLfo1, 0.40f, CvLfo2, 0.40f); rates (0.43f, 0.31f);
                p.mix = 1.0f;
                break;
            case 4:
                p.routing = RouteStereo; phases (500.0f, 900.0f); cv (CvLfo1, 0.40f, CvLfo2, 0.40f); rates (0.61f, 0.43f);
                p.mix = 1.0f;
                break;
            case 5:
                p.routing = RouteSeries; phases (700.0f, 700.0f); cv (CvLfo1, 0.26f, CvLfo1, 0.26f); rates (5.2f, 0.17f);
                p.mix = 1.0f;
                break;
            case 6:
                p.routing = RouteMonoToStereo; phases (160.0f, 1600.0f); cv (CvOff, 0.0f, CvOff, 0.0f);
                p.mix = 1.0f;
                break;
            case 7:
                p.routing = RouteSeries; phases (500.0f, 900.0f); cv (CvLfo1, 0.36f, CvLfo1, 0.36f);
                p.lfoShape[0] = ShapeTriangle; p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (3);
                break;
            case 8:
                p.routing = RouteStereo; phases (700.0f, 700.0f); cv (CvLfo1, 0.34f, CvLfo2, 0.34f); rates (0.40f, 0.31f);
                p.lfoShape[0] = p.lfoShape[1] = ShapeRandomSmooth;
                break;
            case 9:
                p.routing = RouteSeries; phases (261.62556f / kLowerNotch, 261.62556f / kLowerNotch); cv (CvOff, 0.0f, CvOff, 0.0f);
                p.keys = 1.0f; p.glide = std::log (0.06f / 0.005f) / std::log (400.0f);       // 60 ms
                break;
            default: break;                               // Init
        }
        return p;
    }

    inline Params presetParams (int index)
    {
        const int i = std::clamp (index, 0, kNumPresets - 1);
        Params p = presetBase (i);
        if (i > 0) p.level = levelKnobFor (kLevelDb[i]);
        return p;
    }
} // namespace presets
} // namespace da
