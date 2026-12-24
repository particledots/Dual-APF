#include "dualapf/Engine.h"

#include <cstring>

namespace da
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    inline double onePoleCoef (double seconds, double rate) { return 1.0 - std::exp (-1.0 / (seconds * rate)); }
}

Engine::Engine()
{
    for (int k = 0; k < 2; ++k)
    {
        shownHz[k].store (phaseHz (params.phase[k]));
        shownLfo[k].store (0.0f);
        inMeter[k].store (0.0f);
        outMeter[k].store (0.0f);
    }
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    highest = std::log2 (std::min (kHighestHz, 0.45 * sr));
    kPitch  = onePoleCoef (0.003, sr);            // the Phase sliders and the notes
    kKnob   = onePoleCoef (0.005, sr);            // CV Amount, Mix, Level
    kSwitch = onePoleCoef (0.005, sr);            // menus and switches: about 25 ms from one to the other
    kLfo    = onePoleCoef (0.001, sr);            // the LFOs' band limit (two of these: about 100 Hz)
    holdSamples = (int) (kSidechainHold * sr);
    reset();
}

double Engine::targetLog (int k) const
{
    const double keys = std::clamp (params.keys, 0.0f, 1.0f);
    return kLog2Min + kLog2Span * (double) std::clamp (params.phase[k], 0.0f, 1.0f) + keys * ((double) glideNote - 60.0) / 12.0;
}

void Engine::reset()
{
    const Params& P = params;
    glideNote = (float) noteNow;
    for (int k = 0; k < 2; ++k)
    {
        logF[k].set (targetLog (k));
        amount[k].set (std::clamp (P.cvAmount[k], -1.0f, 1.0f));
        for (int s = 0; s < kNumCvSources; ++s) cv[k][s].set (P.cvSource[k] == s ? 1.0 : 0.0);
        for (auto& sd : st[k]) for (auto& stage : sd) stage.z = 0.0;
        auto& L = lfo[k];
        L.phase = 0.0;
        L.seed = k == 0 ? 0x9E3779B9u : 0x7F4A7C15u;
        L.r0 = L.random();
        L.r1 = L.random();
        L.s1 = L.s2 = L.raw (std::clamp (P.lfoShape[k], 0, kNumShapes - 1));
        shownHz[k].store ((float) std::exp2 (std::clamp (logF[k].b, std::log2 (kLowestHz), highest)));
        shownLfo[k].store (L.s2);
    }
    for (int r = 0; r < kNumRoutings; ++r) route[r].set (P.routing == r ? 1.0 : 0.0);
    twoPole.set (P.poles1 == TwoPole ? 1.0 : 0.0);
    mix.set (std::clamp (P.mix, 0.0f, 1.0f));
    level.set (levelGain (P.level));
    side.set (0.0);
    scHold = trackHold = 0;
    scFeeding.store (false);
}

// ------------------------------------------------------------------------------------------------ LFOs (from Resona 0-47)

float Engine::Lfo::random()
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float) ((double) seed / 4294967295.0 * 2.0 - 1.0);
}

float Engine::Lfo::raw (int shape) const
{
    const float p = (float) phase;
    switch (shape)
    {
        case ShapeTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case ShapeSawUp:        return 2.0f * p - 1.0f;
        case ShapeSawDown:      return 1.0f - 2.0f * p;
        case ShapeSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case ShapeRandomSteps:  return r1;
        case ShapeRandomSmooth: return r0 + (r1 - r0) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        default:                return (float) std::sin (2.0 * kPi * phase);
    }
}

void Engine::setTransport (double tempo, bool playing, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    hostPlaying = playing;
    ppqNow = ppq;
    transportNew = true;
}

// ------------------------------------------------------------------------------------------------ notes (last note wins)

void Engine::noteOn (int note)
{
    note = std::clamp (note, 0, 127);
    noteOff (note);
    if (stackSize < 128) noteStack[stackSize++] = note;
    noteNow = note;
}

void Engine::noteOff (int note)
{
    for (int i = 0; i < stackSize; ++i)
        if (noteStack[i] == note)
        {
            std::memmove (noteStack + i, noteStack + i + 1, sizeof (int) * (size_t) (stackSize - i - 1));
            --stackSize;
            break;
        }
    // Letting go of the last note goes back to one still held; with none held, the filters stay where they are.
    if (note == noteNow && stackSize > 0) noteNow = noteStack[stackSize - 1];
}

// ------------------------------------------------------------------------------------------------ audio

void Engine::process (const float* inL, const float* inR, const float* sideL, const float* sideR, float* outL, float* outR,
                      int numSamples)
{
    const Params& P = params;
    const double glideT = (double) glideSeconds (P.glide);
    const float glideCoef = glideT > 0.0 ? (float) (1.0 - std::exp (-4.605170185988092 / (glideT * sr))) : 1.0f;
    const double tAmt[2] = { std::clamp (P.cvAmount[0], -1.0f, 1.0f), std::clamp (P.cvAmount[1], -1.0f, 1.0f) };
    const double tMix = std::clamp (P.mix, 0.0f, 1.0f), tLevel = levelGain (P.level);
    const double tTwo = P.poles1 == TwoPole ? 1.0 : 0.0;
    const double lowest = std::log2 (kLowestHz);

    double lfoInc[2];
    for (int k = 0; k < 2; ++k)
        lfoInc[k] = (P.lfoSync[k] ? bpm / 60.0 / kDivisionBeats[divisionIndex (P.lfoRate[k])] : (double) lfoHz (P.lfoRate[k])) / sr;
    bool wrapDue[2] = { false, false };          // a synced LFO moved on to a new cycle at the block's start
    if (transportNew)
    {
        transportNew = false;
        if (hostPlaying && ppqNow >= 0.0)
            for (int k = 0; k < 2; ++k)
                if (P.lfoSync[k])
                {
                    auto& L = lfo[k];
                    const double beats = kDivisionBeats[divisionIndex (P.lfoRate[k])];
                    const double ph = ppqNow / beats - std::floor (ppqNow / beats);
                    if (ph < L.phase - 0.5) { L.phase = ph; wrapDue[k] = true; }                          // a new cycle began
                    else if (ph > L.phase + 0.5) { if (! (L.phase < 0.05 && ph > 0.95)) L.phase = ph; }   // moved back
                    else L.phase = ph;                                                                    // a small correction
                }
    }

    float peakIn[2] = {}, peakOut[2] = {};
    double sumLog[2] = {};

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- the input: the track, or the side chain while the track has been silent for 2 s and the side chain plays
        const double tl = inL != nullptr ? inL[i] : 0.0f;
        const double tr = inR != nullptr ? inR[i] : tl;
        const double sl = sideL != nullptr ? sideL[i] : 0.0f;
        const double srr = sideR != nullptr ? sideR[i] : sl;
        if (std::fabs (sl) + std::fabs (srr) > 1.0e-6) scHold = holdSamples; else if (scHold > 0) --scHold;
        if (std::fabs (tl) + std::fabs (tr) > 1.0e-6) trackHold = holdSamples; else if (trackHold > 0) --trackHold;
        side.to (scHold > 0 && trackHold == 0 ? 1.0 : 0.0, kSwitch);
        const double x[2] = { tl + side.b * (sl - tl), tr + side.b * (srr - tr) };
        const double sideMono = 0.5 * (sl + srr);

        // ---- the LFOs
        for (int k = 0; k < 2; ++k)
        {
            auto& L = lfo[k];
            bool wrapped = wrapDue[k];
            wrapDue[k] = false;
            L.phase += lfoInc[k];
            if (L.phase >= 1.0) { L.phase -= std::floor (L.phase); wrapped = true; }
            if (wrapped) { L.r0 = L.r1; L.r1 = L.random(); }
            const float r = L.raw (std::clamp (P.lfoShape[k], 0, kNumShapes - 1));
            L.s1 += (float) kLfo * (r - L.s1);                  // no shape has a hard edge
            L.s2 += (float) kLfo * (L.s1 - L.s2);
        }

        // ---- smoothed controls
        glideNote += glideCoef * ((float) noteNow - glideNote);
        for (int r = 0; r < kNumRoutings; ++r) route[r].to (P.routing == r ? 1.0 : 0.0, kSwitch);
        twoPole.to (tTwo, kSwitch);
        mix.to (tMix, kKnob);
        level.to (tLevel, kKnob);

        // ---- each channel's centre, and its stage's rotation
        Coef co[2];
        for (int k = 0; k < 2; ++k)
        {
            logF[k].to (targetLog (k), kPitch);
            amount[k].to (tAmt[k], kKnob);
            for (int s = 0; s < kNumCvSources; ++s) cv[k][s].to (P.cvSource[k] == s ? 1.0 : 0.0, kSwitch);
            const double src = cv[k][CvLfo1].b * lfo[0].s2 + cv[k][CvLfo2].b * lfo[1].s2 + cv[k][CvSide].b * sideMono;
            const double lg = std::clamp (logF[k].b + (double) kCvOctaves * amount[k].b * src, lowest, highest);
            sumLog[k] += lg;
            const double g = std::tan (kPi * std::exp2 (lg) / sr);
            co[k].c = (1.0 - g) / (1.0 + g);
            co[k].s = 2.0 * std::sqrt (g) / (1.0 + g);
        }

        // ---- the filters, with what each routing feeds them
        const double wPar = route[RouteParallel].b, wSer = route[RouteSeries].b, wM2s = route[RouteMonoToStereo].b;
        const double wCh1 = route[RouteCh1].b, wSt = route[RouteStereo].b, two = twoPole.b;
        const double mono = 0.5 * (x[0] + x[1]);
        auto channel1 = [&] (int sd, double in)
        {
            const double a = pass (st[0][sd][0], co[0], in);
            const double b = pass (st[0][sd][1], co[0], a);     // always running, so switching to it finds it ready
            return a + two * (b - a);
        };
        auto channel2 = [&] (int sd, double in) { return pass (st[1][sd][1], co[1], pass (st[1][sd][0], co[1], in)); };
        const double y1l = channel1 (0, x[0] + wM2s * (mono - x[0]));
        const double y1r = channel1 (1, x[1]);
        const double y2l = channel2 (0, x[0] + wSer * (y1l - x[0]));
        const double y2r = channel2 (1, x[1] + wSer * (y1r - x[1]) + wM2s * (mono - x[1]));
        const double wet[2] = { (wCh1 + wM2s + wSt) * y1l + wPar * 0.5 * (y1l + y2l) + wSer * y2l,
                                wCh1 * y1r + wPar * 0.5 * (y1r + y2r) + (wSer + wM2s + wSt) * y2r };

        // ---- Mix, Level
        for (int sd = 0; sd < 2; ++sd)
        {
            const float o = (float) (level.b * (x[sd] + mix.b * (wet[sd] - x[sd])));
            (sd == 0 ? outL : outR)[i] = o;
            peakIn[sd] = std::max (peakIn[sd], (float) std::fabs (x[sd]));
            peakOut[sd] = std::max (peakOut[sd], std::fabs (o));
        }
    }

    // Safety: never keep a broken or vanishing state.
    bool ok = true;
    for (auto& ch : st) for (auto& sd : ch) for (auto& stage : sd)
    {
        if (! std::isfinite (stage.z)) ok = false;
        if (std::fabs (stage.z) < 1.0e-30) stage.z = 0.0;
    }
    if (! ok) for (auto& ch : st) for (auto& sd : ch) for (auto& stage : sd) stage.z = 0.0;

    for (int k = 0; k < 2 && numSamples > 0; ++k)
    {
        shownHz[k].store ((float) std::exp2 (sumLog[k] / numSamples), std::memory_order_relaxed);
        shownLfo[k].store (lfo[k].s2, std::memory_order_relaxed);
        inMeter[k].store (peakIn[k], std::memory_order_relaxed);
        outMeter[k].store (peakOut[k], std::memory_order_relaxed);
    }
    scFeeding.store (side.b > 0.5, std::memory_order_relaxed);
}

} // namespace da
