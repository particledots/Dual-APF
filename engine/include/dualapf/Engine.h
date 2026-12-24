// DUAL-APF engine: two all-pass filters whose phase can be moved, inspired by the Instruō dåpf (not a copy, not
// affiliated; the module is analogue, and only its manual was used, to understand the controls). Plain C++17, no plugin code.
//
// An all-pass filter leaves every frequency at its own level and only turns its phase. One stage here is the bilinear
// one-pole all-pass, (1 - s/w) / (1 + s/w): no turn far below its centre, -90 degrees at the centre, -180 far above. A
// 2-pole channel is two equal stages one after the other: -180 at the centre, -360 far above.
//
// Each stage is written as a rotation (the "normalised ladder"):  out = -c in + s z,  z = s in + c z,  c^2 + s^2 = 1.
// A rotation neither adds nor loses energy, so however fast the centre moves (automation, LFOs, audio-rate side chain),
// the filters cannot build up level. There is no oversampling: the level is exactly flat, the phase is exact at the
// centre at every sample rate, and there is no latency.
//
// Signal flow (every sample): the track (or the side chain, when it stands in for a silent track) -> the routing's
// channels -> Mix with the dry track -> Level. Left and right always have their own filters.
// Centre of each channel: its Phase slider + Keys x (the last MIDI note, sliding with Glide, from middle C) + CV Amount x
// 5 octaves x its CV source.
//
// Every switch and menu is a set of weights that always add up to 1 and move smoothly (about 25 ms), so changing one,
// even in the middle of another change, never clicks.

#pragma once
#include "Params.h"

#include <atomic>

namespace da
{
    class Engine
    {
    public:
        static constexpr double kSidechainHold = 2.0;   // seconds of track silence before the side chain takes over

        Engine();
        void prepare (double sampleRate);
        void reset();

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        void noteOn (int note);
        void noteOff (int note);
        void allNotesOff() { stackSize = 0; }
        // Logic's tempo and song position, once per block before process(). ppq < 0: unknown.
        void setTransport (double bpm, bool playing, double ppq);

        // inL / inR: the track (inR may be nullptr: mono). sideL / sideR: Logic's side chain (either may be nullptr).
        // outL / outR: numSamples each. Never writes to the inputs.
        void process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples);

        // For the panel (any thread).
        float centreNow (int k) const   { return shownHz[k & 1].load (std::memory_order_relaxed); }   // Hz, with notes and CV
        float lfoNow (int k) const      { return shownLfo[k & 1].load (std::memory_order_relaxed); }  // -1 .. 1
        float inPeak (int side) const   { return inMeter[side & 1].load (std::memory_order_relaxed); }
        float outPeak (int side) const  { return outMeter[side & 1].load (std::memory_order_relaxed); }
        bool sidechainFeeding() const   { return scFeeding.load (std::memory_order_relaxed); }

    private:
        // Two one-poles one after the other: a move with no corner at either end. It lands exactly on its target.
        struct Smooth
        {
            double a = 0.0, b = 0.0;
            void set (double v) { a = b = v; }
            void to (double target, double k)
            {
                a += k * (target - a);
                b += k * (a - b);
                if (std::fabs (target - b) + std::fabs (target - a) < 1.0e-7) a = b = target;
            }
        };
        struct Stage { double z = 0.0; };
        struct Coef { double c = 0.0, s = 1.0; };
        struct Lfo
        {
            double phase = 0.0;
            float r0 = 0.0f, r1 = 0.0f;           // the random shapes' last and next values
            unsigned seed = 1u;
            float s1 = 0.0f, s2 = 0.0f;           // the band-limiting smoother
            float raw (int shape) const;
            float random();
        };
        static double pass (Stage& st, const Coef& k, double x)
        {
            const double y = k.s * st.z - k.c * x;
            st.z = k.s * x + k.c * st.z;
            return y;
        }
        double targetLog (int channel) const;

        Params params;
        double sr = 48000.0, highest = 20000.0;
        double kPitch = 0.01, kKnob = 0.005, kSwitch = 0.005, kLfo = 0.02;

        Smooth logF[2], amount[2], mix, level, twoPole, side;
        Smooth route[kNumRoutings], cv[2][kNumCvSources];
        Stage st[2][2][2];                        // [channel][side][stage]
        float glideNote = 60.0f;

        int noteStack[128] = {};
        int stackSize = 0, noteNow = 60;

        Lfo lfo[2];
        double bpm = 120.0, ppqNow = -1.0;
        bool hostPlaying = false, transportNew = false;
        int scHold = 0, trackHold = 0, holdSamples = 96000;

        std::atomic<float> shownHz[2], shownLfo[2], inMeter[2], outMeter[2];
        std::atomic<bool> scFeeding { false };
    };
} // namespace da
