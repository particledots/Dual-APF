// DUAL-APF engine: every setting the engine reads, and the curves that turn control positions into sound settings.
// Plain C++17, no plugin code. The list matches the plugin's full control list, fixed in the first build (0.1.0).
// The LFO and Glide curves, the level curve and the synced lengths are Resona 0-47's (from Hashigo LPF), unchanged.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace da
{
    // Channel 1: channel 1 alone, for each side. Parallel: both channels side by side, added at half level each (the
    // module's normalled mono sum). Series: channel 1 into channel 2 (not on the module). Mono to stereo: the mono input,
    // channel 1 on the left, channel 2 on the right. Stereo: left through channel 1, right through channel 2.
    enum Routing { RouteCh1 = 0, RouteParallel, RouteSeries, RouteMonoToStereo, RouteStereo, kNumRoutings };
    enum Poles { OnePole = 0, TwoPole = 1 };
    // A channel's CV: what moves its Phase besides the slider (the module's Phase CV jack).
    enum CvSource { CvOff = 0, CvLfo1, CvLfo2, CvSide, kNumCvSources };
    enum LfoShape { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeRandomSteps, ShapeRandomSmooth, kNumShapes };

    // Phase (0..1): the all-pass filter's centre frequency, 16 Hz .. 16 kHz, exponential (10 octaves; the manual gives no
    // range). A 1-pole filter has turned the phase by 90 degrees there, a 2-pole one by 180.
    inline constexpr float kMinHz = 16.0f, kMaxHz = 16000.0f;
    inline constexpr double kLog2Min = 4.0;                          // log2 (16)
    inline constexpr double kLog2Span = 9.965784284662087;           // log2 (1000)
    inline float phaseHz (float v) { return kMinHz * std::pow (1000.0f, std::clamp (v, 0.0f, 1.0f)); }
    inline float phaseKnobFor (float hz) { return std::log (std::clamp (hz, kMinHz, kMaxHz) / kMinHz) / std::log (1000.0f); }
    // CV Amount (the attenuverter): -1 .. +1; at full, a full-size source (-1 .. +1) moves the centre +-5 octaves.
    inline constexpr float kCvOctaves = 5.0f;
    // Notes and CV can carry the centre a little past the slider's ends: 8 Hz .. 20 kHz (45% of a low sample rate).
    inline constexpr double kLowestHz = 8.0, kHighestHz = 20000.0;

    // The phase of one all-pass stage at f, exactly as the engine makes it (degrees, 0 .. -180).
    inline double stagePhase (double f, double centre, double sampleRate)
    {
        constexpr double pi = 3.14159265358979323846;
        return -2.0 * std::atan2 (std::tan (pi * f / sampleRate), std::tan (pi * centre / sampleRate)) * 180.0 / pi;
    }

    // Glide (0..1): off at 0, then 5 ms .. 2 s: the time the notes' part takes to get 99% of the way.
    inline float glideSeconds (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        return v <= 0.0f ? 0.0f : 0.005f * std::pow (400.0f, v);
    }

    // Level (0..1): silent at 0, 0 dB at 0.75, +12 dB at full.
    inline constexpr float kLevelUnity = 0.75f;
    inline float levelGain (float v)
    {
        v = std::clamp (v, 0.0f, 1.0f);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }

    // LFO rate 0.01 .. 20 Hz.
    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, std::clamp (v, 0.0f, 1.0f)); }
    // LFO Sync on: the Rate knob picks one of these lengths of one cycle (in beats; a bar is 4 beats), slowest first.
    inline constexpr int kNumDivisions = 16;
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 dot",
                                                                   "1/2 trip", "1/4", "1/8 dot", "1/4 trip", "1/8", "1/16 dot",
                                                                   "1/8 trip", "1/16", "1/16 trip", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (std::clamp (v, 0.0f, 1.0f) * (float) kNumDivisions), 0, kNumDivisions - 1); }

    // "1.20 kHz" / "640 Hz" / "45.3 Hz"
    inline void formatHz (float hz, char* buf, int size)
    {
        if (hz >= 999.5f) std::snprintf (buf, (size_t) size, "%.2f kHz", hz / 1000.0f);
        else if (hz >= 99.95f) std::snprintf (buf, (size_t) size, "%.0f Hz", hz);
        else std::snprintf (buf, (size_t) size, "%.1f Hz", hz);
    }

    struct Params       // the first-load settings
    {
        int routing = RouteSeries;
        float phase[2] = { 0.45f, 0.65f };                 // 358 Hz, 1.43 kHz
        int poles1 = TwoPole;                              // channel 2 is always 2-pole, as on the module
        int cvSource[2] = { CvLfo1, CvLfo2 };
        float cvAmount[2] = { 0.30f, 0.30f };
        float keys = 1.0f;                                 // 1 = one semitone per note, from middle C
        float glide = 0.0f;
        float lfoRate[2] = { 0.418f, 0.373f };             // 0.24 Hz, 0.17 Hz
        int lfoShape[2] = { ShapeSine, ShapeTriangle };
        bool lfoSync[2] = { false, false };
        float mix = 0.5f;
        float level = 0.75f + 0.25f * 2.0f / 12.0f;        // +2 dB: about as loud as the track
    };
} // namespace da
