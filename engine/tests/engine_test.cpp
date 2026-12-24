// DUAL-APF engine self-test. Plain C++, no plugin code, no Logic: the build workflow runs it on every push and fails if any
// check fails. Every measurement is made on the sound the engine produces. All-pass maths is exact, so it is proved here:
// the filters alone are flat at every frequency and their phase is the 1-pole and 2-pole theory's, at 44.1, 48 and 96 kHz.
// "--match" prints the Level each preset would need to be level matched (used once, to fill in Presets.h).

#include <dualapf/Engine.h>
#include <dualapf/Presets.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace da;
using Cx = std::complex<double>;

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------------------------------------ helpers

struct Out { std::vector<float> l, r; };
using Src = std::function<void (long i, float& l, float& r, float& sl, float& sr)>;
struct Note { long at; int note; bool on; };

// Runs an engine for 'seconds' in blocks of 'block' (notes split a block, as in the plugin). before(i) runs before each.
static void run (Engine& e, double sr, double seconds, const Src& src, Out& out, int block = 256,
                 const std::vector<Note>& notes = {}, const std::function<void (long)>& before = {}, bool sideChain = false)
{
    const long total = (long) std::lround (seconds * sr);
    std::vector<float> il ((size_t) block), ir ((size_t) block), sl ((size_t) block), srr ((size_t) block), ol ((size_t) block), orr ((size_t) block);
    const long base = (long) out.l.size();
    long done = 0;
    size_t ni = 0;
    while (done < total)
    {
        int n = (int) std::min<long> (block, total - done);
        if (before) before (base + done);
        while (ni < notes.size() && notes[ni].at <= base + done)
        {
            if (notes[ni].on) e.noteOn (notes[ni].note); else e.noteOff (notes[ni].note);
            ++ni;
        }
        if (ni < notes.size() && notes[ni].at < base + done + n) n = (int) (notes[ni].at - base - done);
        for (int i = 0; i < n; ++i)
        {
            float a = 0, b = 0, c = 0, d = 0;
            if (src) src (base + done + i, a, b, c, d);
            il[(size_t) i] = a; ir[(size_t) i] = b; sl[(size_t) i] = c; srr[(size_t) i] = d;
        }
        e.process (il.data(), ir.data(), sideChain ? sl.data() : nullptr, sideChain ? srr.data() : nullptr, ol.data(), orr.data(), n);
        for (int i = 0; i < n; ++i) { out.l.push_back (ol[(size_t) i]); out.r.push_back (orr[(size_t) i]); }
        done += n;
    }
}
static Src sine (double sr, double hz, float amp)
{
    return [=] (long i, float& l, float& r, float&, float&) { l = r = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr); };
}
static Src noise (unsigned seed, float amp)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [=] (long, float& l, float& r, float&, float&) { std::uniform_real_distribution<float> u (-1.0f, 1.0f); l = amp * u (*g); r = amp * u (*g); };
}
// Pink noise (equal energy per octave; Paul Kellet's filter).
static Src pink (unsigned seed, float amp)
{
    struct St { std::mt19937 g; double b[7] = {}; };
    auto st = std::make_shared<St>();
    st->g.seed (seed);
    return [=] (long, float& l, float& r, float&, float&)
    {
        std::uniform_real_distribution<double> u (-1.0, 1.0);
        auto& b = st->b;
        const double w = u (st->g);
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
        b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
        const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
        b[6] = w * 0.115926;
        l = r = (float) (amp * p * 0.11);
    };
}

static double rmsOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double peakOf (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double m = 0.0;
    for (size_t i = a; i < b; ++i) m = std::isfinite (v[i]) ? std::max (m, (double) std::fabs (v[i])) : 1.0e9;
    return m;
}
static double db (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
static std::unique_ptr<Engine> make (const Params& p, double sr)
{
    auto e = std::make_unique<Engine>();
    e->setParams (p);
    e->prepare (sr);
    return e;
}
// Settings with nothing moving, all wet, Level 0 dB.
static Params still (int routing, float hz1, float hz2, int poles = TwoPole)
{
    Params p;
    p.routing = routing; p.poles1 = poles;
    p.phase[0] = phaseKnobFor (hz1); p.phase[1] = phaseKnobFor (hz2);
    p.cvSource[0] = p.cvSource[1] = CvOff;
    p.mix = 1.0f; p.level = kLevelUnity;
    return p;
}
// The response to one full-scale sample at the input (left, right or both), and from it the exact gain and phase at any
// frequency.
struct Response
{
    Out o; double sr;
    Response (const Params& p, double rate, float l = 1.0f, float r = 1.0f, double seconds = 0.6, int note = -1) : sr (rate)
    {
        auto e = make (p, rate);
        long at = 0;
        if (note >= 0) { e->noteOn (note); Out skip; run (*e, rate, 0.5, {}, skip); }
        run (*e, rate, seconds, [=] (long i, float& a, float& b, float&, float&) { a = i == at ? l : 0.0f; b = i == at ? r : 0.0f; }, o);
    }
    Cx at (double hz, int side = 0) const
    {
        const auto& v = side == 0 ? o.l : o.r;
        const Cx step = std::polar (1.0, -2.0 * kPi * hz / sr);
        Cx sum = 0.0;
        for (size_t i = v.size(); i-- > 0;) sum = sum * step + (double) v[i];
        return sum;
    }
};
static Cx theory (double hz, double centre, double sr, int stages) { return std::polar (1.0, stages * stagePhase (hz, centre, sr) * kPi / 180.0); }
static double angle (Cx a, Cx b) { return std::fabs (std::arg (a / b)) * 180.0 / kPi; }
// The deepest point between two frequencies (golden section after a scan).
static double notchBetween (const Response& r, double lo, double hi, double* depth = nullptr, int side = 0)
{
    double best = lo, bv = 1.0e9;
    for (int i = 0; i <= 200; ++i) { const double f = lo * std::pow (hi / lo, i / 200.0), v = std::abs (r.at (f, side)); if (v < bv) { bv = v; best = f; } }
    const double q = std::pow (hi / lo, 1.0 / 200.0);
    double a = best / q, b = best * q;
    for (int i = 0; i < 40; ++i)
    {
        const double c = a + 0.381966 * (b - a), d = a + 0.618034 * (b - a);
        if (std::abs (r.at (c, side)) < std::abs (r.at (d, side))) b = d; else a = c;
    }
    if (depth != nullptr) *depth = db (std::abs (r.at (0.5 * (a + b), side)));
    return 0.5 * (a + b);
}
static double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

// ------------------------------------------------------------------------------------------------ 1. flat, and in phase

static void testFlatAndPhase()
{
    double worstDb = 0.0, worstPhase = 0.0;
    int points = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        double an2k = 0.0, an10k = 0.0;
        for (float c1 : { 16.0f, 120.0f, 506.0f, 2500.0f, 16000.0f })
        {
            const float c2 = c1 < 1000.0f ? c1 * 7.0f : c1 / 7.0f;
            struct T { int routing, poles; };
            for (T t : { T { RouteCh1, OnePole }, T { RouteCh1, TwoPole }, T { RouteSeries, OnePole }, T { RouteSeries, TwoPole },
                         T { RouteMonoToStereo, OnePole }, T { RouteStereo, TwoPole } })
            {
                const Response r (still (t.routing, c1, c2, t.poles), sr);
                const int s1 = t.poles == OnePole ? 1 : 2;
                for (int side = 0; side < 2; ++side)
                    for (double f = 20.0; f < std::min (20000.0, 0.499 * sr); f *= 1.07)
                    {
                        const Cx h = r.at (f, side);
                        Cx want;
                        if (t.routing == RouteCh1) want = theory (f, c1, sr, s1);
                        else if (t.routing == RouteSeries) want = theory (f, c1, sr, s1) * theory (f, c2, sr, 2);
                        else want = side == 0 ? theory (f, c1, sr, s1) : theory (f, c2, sr, 2);
                        worstDb = std::max (worstDb, std::fabs (db (std::abs (h))));
                        worstPhase = std::max (worstPhase, angle (h, want));
                        ++points;
                    }
            }
            // against the analogue curve, for the README (information)
            for (double f = 20.0; f <= 10000.0; f *= 1.05)
            {
                const double d = std::fabs (stagePhase (f, c1, sr) + 2.0 * std::atan (f / c1) * 180.0 / kPi);
                if (f <= 2000.0) an2k = std::max (an2k, d);
                an10k = std::max (an10k, d);
            }
        }
        std::printf ("analogue: %.1f kHz, one stage against the analogue curve: within %.1f degrees below 2 kHz, %.1f below 10 kHz\n", sr / 1000.0, an2k, an10k);
    }
    CHECK (worstDb < 0.001, "the filters alone are flat at every frequency (worst %.6f dB)", worstDb);
    CHECK (worstPhase < 0.01, "their phase is the 1-pole and 2-pole theory's (worst %.5f degrees)", worstPhase);
    std::printf ("flat: %d points at 44.1, 48 and 96 kHz: level within %.6f dB, phase within %.5f degrees of theory\n", points, worstDb, worstPhase);

    // at the centre: 90 degrees (1-pole), 180 (2-pole), 180 (channel 2)
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (float c : { 100.0f, 1000.0f, 8000.0f })
        {
            const double p1 = angle (Response (still (RouteCh1, c, c, OnePole), sr).at (c), 1.0);
            const double p2 = angle (Response (still (RouteCh1, c, c, TwoPole), sr).at (c), 1.0);
            const double p3 = angle (Response (still (RouteStereo, 300.0f, c, TwoPole), sr).at (c, 1), 1.0);
            CHECK (std::fabs (p1 - 90.0) < 0.05 && std::fabs (p2 - 180.0) < 0.05 && std::fabs (p3 - 180.0) < 0.05,
                   "%.0f Hz at %.0f: 1-pole %.3f, 2-pole %.3f, channel 2 %.3f degrees at the centre", c, sr, p1, p2, p3);
        }
    // the slider from end to end, for a 1 kHz tone: the manual's 180 and 360 degrees (its ends are never quite reached)
    const double t1 = stagePhase (1000.0, 16000.0, 48000.0) - stagePhase (1000.0, 16.0, 48000.0);
    CHECK (t1 > 165.0 && t1 < 180.0, "the whole slider turns a 1 kHz tone by %.1f (1-pole) and %.1f degrees (2-pole)", t1, 2.0 * t1);
    std::printf ("slider: end to end a 1 kHz tone turns by %.1f degrees (1-pole), %.1f (2-pole)\n", t1, 2.0 * t1);
}

// ------------------------------------------------------------------------------------------------ 2. routings and notches

static void testRoutings()
{
    const double sr = 48000.0;
    // the left input reaches only the left output where each side has its own filters, and Stereo keeps them apart
    for (int rt : { RouteCh1, RouteParallel, RouteSeries, RouteStereo })
    {
        const Response l (still (rt, 300.0f, 2000.0f), sr, 1.0f, 0.0f);
        CHECK (peakOf (l.o.l, 0, 28800) > 0.1 && peakOf (l.o.r, 0, 28800) == 0.0, "routing %d: the left input is heard on the left only", rt);
    }
    {
        const Response l (still (RouteMonoToStereo, 300.0f, 2000.0f), sr, 1.0f, 0.0f);
        CHECK (std::fabs (std::abs (l.at (700.0, 0)) - 0.5) < 1e-4 && std::fabs (std::abs (l.at (700.0, 1)) - 0.5) < 1e-4,
               "Mono to stereo: the left input reaches both sides at half level (a mono sum)");
    }
    // Mix 0% and Level 0 dB: the track, bit for bit, in every routing, whatever else is set
    for (int rt = 0; rt < kNumRoutings; ++rt)
    {
        Params p; p.routing = rt; p.mix = 0.0f; p.level = kLevelUnity;
        auto e = make (p, sr);
        Out o; auto src = noise (4, 0.8f);
        run (*e, sr, 0.5, src, o);
        auto again = noise (4, 0.8f);
        int diff = 0;
        for (size_t i = 0; i < o.l.size(); ++i) { float a, b, c, d; again (0, a, b, c, d); if (a != o.l[i] || b != o.r[i]) ++diff; }
        CHECK (diff == 0, "routing %d: Mix 0%% and Level 0 dB give the track back unchanged (%d samples differ)", rt, diff);
    }
    // Channel 1, 2-pole, half dry: one deep notch at the slider's frequency
    double worst = 0.0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float c : { 100.0f, 800.0f, 6000.0f })
        {
            Params p = still (RouteCh1, c, c); p.mix = 0.5f;
            double depth;
            const double n = notchBetween (Response (p, rate), c * 0.5, std::min (c * 2.0, 0.45 * rate), &depth);
            worst = std::max (worst, std::fabs (cents (n, c)));
            CHECK (std::fabs (cents (n, c)) < 2.0 && depth < -60.0, "one channel, half dry, %.0f: the notch at %.1f Hz, %.0f dB", rate, n, depth);
        }
    std::printf ("notches: channel 1, half dry: at the slider's frequency within %.2f cents\n", worst);
    // Channel 1, 1-pole, half dry: no notch, the treble softened (3 dB down at the centre), the bass kept
    {
        Params p = still (RouteCh1, 1000.0f, 1000.0f, OnePole); p.mix = 0.5f;
        const Response r (p, sr);
        CHECK (std::fabs (db (std::abs (r.at (1000.0))) + 3.01) < 0.05 && std::fabs (db (std::abs (r.at (20.0)))) < 0.01 && db (std::abs (r.at (15000.0))) < -20.0,
               "1-pole, half dry: %.2f dB at the centre, bass %.2f, 15 kHz %.1f", db (std::abs (r.at (1000.0))), db (std::abs (r.at (20.0))), db (std::abs (r.at (15000.0))));
    }
    // Series, half dry: two deep notches, where the total phase is -180 and -540
    for (float ratio : { 1.0f, 4.0f })
    {
        const float a = 800.0f / std::sqrt (ratio), b = 800.0f * std::sqrt (ratio);
        Params p = still (RouteSeries, a, b); p.mix = 0.5f;
        const Response r (p, sr);
        double d1, d2;
        const double n1 = notchBetween (r, 100.0, 800.0, &d1), n2 = notchBetween (r, 800.0, 6000.0, &d2);
        const double t1 = 2.0 * (stagePhase (n1, a, sr) + stagePhase (n1, b, sr)), t2 = 2.0 * (stagePhase (n2, a, sr) + stagePhase (n2, b, sr));
        CHECK (d1 < -60.0 && d2 < -60.0 && std::fabs (t1 + 180.0) < 0.2 && std::fabs (t2 + 540.0) < 0.2,
               "Series, half dry: notches at %.0f Hz (%.0f dB, %.1f degrees) and %.0f Hz (%.0f dB, %.1f)", n1, d1, t1, n2, d2, t2);
        std::printf ("notches: Series, half dry, sliders %.0f octaves apart: %.0f Hz (%.0f dB) and %.0f Hz (%.0f dB)\n", std::log2 (ratio), n1, d1, n2, d2);
    }
    // Parallel, no dry: nothing at all when the sliders agree; two deep notches 4 octaves apart; still none at 2
    {
        double flat = 0.0;
        const Response same (still (RouteParallel, 800.0f, 800.0f), sr);
        for (double f = 20.0; f < 20000.0; f *= 1.1) flat = std::max (flat, std::fabs (db (std::abs (same.at (f)))));
        CHECK (flat < 0.001, "Parallel with both sliders the same: flat (%.5f dB)", flat);
        double d1, d2, dm;
        const Response far (still (RouteParallel, 200.0f, 3200.0f), sr);
        const double n1 = notchBetween (far, 100.0, 790.0, &d1), n2 = notchBetween (far, 810.0, 8000.0, &d2);
        notchBetween (Response (still (RouteParallel, 400.0f, 1600.0f), sr), 100.0, 8000.0, &dm);
        CHECK (d1 < -50.0 && d2 < -50.0 && dm > -13.0 && dm < -9.0, "Parallel: 4 octaves apart notches at %.0f (%.0f dB) and %.0f Hz (%.0f dB); 2 octaves: a dip of %.1f dB", n1, d1, n2, d2, dm);
        std::printf ("notches: Parallel, no dry, 4 octaves apart: %.0f Hz (%.0f dB) and %.0f Hz (%.0f dB); 2 octaves apart a dip of %.1f dB; together flat\n", n1, d1, n2, d2, dm);
    }
    // never louder than the track at any frequency, in any routing and Mix (Level 0 dB)
    double top = -100.0;
    for (int rt = 0; rt < kNumRoutings; ++rt)
        for (float m : { 0.25f, 0.5f, 0.75f, 1.0f })
            for (int pl : { OnePole, TwoPole })
            {
                Params p = still (rt, 250.0f, 1900.0f, pl); p.mix = m;
                const Response r (p, sr);
                for (double f = 20.0; f < 20000.0; f *= 1.2) for (int sd = 0; sd < 2; ++sd) top = std::max (top, db (std::abs (r.at (f, sd))));
            }
    CHECK (top < 0.001, "no routing and Mix makes any frequency louder than the track (%.5f dB)", top);
}

// ------------------------------------------------------------------------------------------------ 3. notes

static void testNotes()
{
    const double sr = 48000.0;
    double worst = 0.0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int note : { 36, 48, 60, 72, 84, 96 })
        {
            Params p = still (RouteCh1, 261.62556f, 1000.0f); p.mix = 0.5f;
            const double want = 261.62556 * std::exp2 ((note - 60) / 12.0);
            const double got = notchBetween (Response (p, rate, 1.0f, 1.0f, 0.6, note), want * 0.7, want * 1.4);
            worst = std::max (worst, std::fabs (cents (got, want)));
        }
    CHECK (worst < 2.0, "Keys 100%%: C2 to C7 move the notch to the note (worst %.2f cents)", worst);
    std::printf ("tracking: Keys 100%%, C2 to C7: worst %.2f cents\n", worst);
    // both channels follow
    {
        Params p = still (RouteStereo, 400.0f, 900.0f); p.mix = 0.5f;
        const Response r (p, sr, 1.0f, 1.0f, 0.6, 72);
        const double a = notchBetween (r, 500.0, 1200.0, nullptr, 0), b = notchBetween (r, 1200.0, 3000.0, nullptr, 1);
        CHECK (std::fabs (cents (a, 800.0)) < 2.0 && std::fabs (cents (b, 1800.0)) < 2.0, "an octave up moves both channels an octave: %.1f and %.1f Hz", a, b);
        p.keys = 0.5f;
        CHECK (std::fabs (cents (notchBetween (Response (p, sr, 1.0f, 1.0f, 0.6, 72), 400.0, 800.0), 400.0) - 600.0) < 2.0, "Keys 50%% moves half as far");
        p.keys = 0.0f;
        CHECK (std::fabs (cents (notchBetween (Response (p, sr, 1.0f, 1.0f, 0.6, 72), 300.0, 600.0), 400.0)) < 2.0, "Keys 0%% ignores notes");
    }
    // Keyed Notches: the lower notch on the note
    {
        Params p = presets::presetParams (9);
        for (int note : { 45, 57, 69 })
        {
            const double want = 440.0 * std::exp2 ((note - 69) / 12.0);
            double depth;
            const double got = notchBetween (Response (p, sr, 1.0f, 1.0f, 0.6, note), want * 0.7, want * 1.4, &depth);
            CHECK (std::fabs (cents (got, want)) < 5.0 && depth < -40.0, "Keyed Notches: note %d cuts %.1f Hz (note %.1f), %.0f dB", note, got, want, depth);
        }
    }
    // Glide's time, and last note wins
    {
        Params p = still (RouteCh1, 261.62556f, 1000.0f); p.glide = std::log (0.2f / 0.005f) / std::log (400.0f);
        auto e = make (p, sr);
        Out o;
        e->noteOn (72);
        double t99 = 0.0;
        for (int i = 0; i < 1000 && t99 == 0.0; ++i) { run (*e, sr, 0.001, {}, o, 48); if (e->centreNow (0) > 261.62556 * std::exp2 (0.99)) t99 = 0.001 * (i + 1); }
        CHECK (t99 > 0.19 && t99 < 0.22, "Glide 0.2 s: 99%% of the way after %.3f s", t99);
        e->noteOn (48); e->noteOff (48);
        run (*e, sr, 1.0, {}, o);
        CHECK (std::fabs (cents (e->centreNow (0), 523.2511)) < 2.0, "letting a note go returns to the one still held");
        e->noteOff (72);
        run (*e, sr, 0.5, {}, o);
        CHECK (std::fabs (cents (e->centreNow (0), 523.2511)) < 2.0, "with no note held the filters stay where they are");
        std::printf ("glide: 99%% of the way in %.3f s for 0.2 s\n", t99);
    }
}

// ------------------------------------------------------------------------------------------------ 4. LFOs and CV

static void testModulation()
{
    const double sr = 48000.0;
    // free rates: count the rising zero crossings
    double worst = 0.0;
    for (float hz : { 0.5f, 2.0f, 7.0f, 15.0f })
    {
        Params p = still (RouteCh1, 500.0f, 500.0f); p.lfoRate[0] = presets::rateKnob (hz);
        auto e = make (p, sr); Out o;
        double first = -1, last = -1, prev = 0; int n = 0;
        for (long i = 0; i < 480000; i += 16)
        {
            run (*e, sr, 16.0 / sr, {}, o, 16);
            const double v = e->lfoNow (0);
            if (i > 0 && prev < 0.0 && v >= 0.0) { const double t = i + 16.0 * (-prev) / (v - prev); if (first < 0) first = t; last = t; ++n; }
            prev = v;
        }
        worst = std::max (worst, std::fabs ((n - 1) * sr / (last - first) / hz - 1.0));
    }
    CHECK (worst < 0.01, "LFO rates within 1%% (worst %.3f%%)", worst * 100.0);
    std::printf ("LFO rates: within %.3f%% (0.5, 2, 7, 15 Hz)\n", worst * 100.0);
    // the shapes: within +-1, and no step faster than about 1 ms
    for (int s = 0; s < kNumShapes; ++s)
    {
        Params p = still (RouteCh1, 500.0f, 500.0f); p.lfoRate[0] = p.lfoRate[1] = 1.0f; p.lfoShape[0] = p.lfoShape[1] = s;
        auto e = make (p, sr); Out o;
        double mx = 0.0, lo = 0.0, step = 0.0, prev = e->lfoNow (0);
        for (int i = 0; i < 48000; ++i)
        {
            run (*e, sr, 1.0 / sr, {}, o, 1);
            const double v = e->lfoNow (0);
            mx = std::max (mx, v); lo = std::min (lo, v); step = std::max (step, std::fabs (v - prev)); prev = v;
        }
        CHECK (mx <= 1.0001 && lo >= -1.0001 && mx > 0.5 && lo < -0.5 && step < 0.02, "LFO shape %d: %.2f to %.2f, largest step %.4f a sample", s, lo, mx, step);
    }
    // synced, 120 bpm, 1/4: a cycle starts on every beat (a sine crosses zero upwards, 2 ms after it: the band limit)
    {
        Params p = still (RouteCh1, 500.0f, 500.0f); p.lfoSync[0] = true; p.lfoRate[0] = presets::divisionKnob (7);
        auto e = make (p, sr); Out o;
        int on = 0, all = 0; double prev = 0;
        for (long i = 0; i < 4 * 48000; i += 16)
        {
            run (*e, sr, 16.0 / sr, {}, o, 16, {}, [&] (long pos) { e->setTransport (120.0, true, (double) (pos + 48000 * 3) / sr * 2.0); });
            const double v = e->lfoNow (0);
            if (i > 0 && prev < 0.0 && v >= 0.0) { ++all; const double t = std::fmod ((double) i / sr, 0.5); if (t < 0.004 || t > 0.499) ++on; }
            prev = v;
        }
        CHECK (all >= 7 && on == all, "synced to 1/4 at 120 bpm: %d of %d cycles start on the beat", on, all);
        std::printf ("synced LFO: %d of %d cycles start on the beat (1/4, 120 bpm)\n", on, all);
    }
    // CV Amount: a full-size source at +100% moves the centre 5 octaves, at -100% the other way, for each source and channel
    double off = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (float amt : { 1.0f, -1.0f, 0.4f })
            for (int src : { (int) CvLfo1, (int) CvLfo2, (int) CvSide })
            {
                Params p = still (RouteStereo, 500.0f, 500.0f);
                p.cvSource[ch] = src; p.cvAmount[ch] = amt;
                p.lfoShape[0] = p.lfoShape[1] = ShapeSquare; p.lfoRate[0] = p.lfoRate[1] = 0.0f;     // +1 for 50 s
                auto e = make (p, sr); Out o;
                run (*e, sr, 0.3, [] (long, float& l, float& r, float& sl, float& s2) { l = r = 0.1f; sl = s2 = 1.0f; }, o, 256, {}, {}, true);
                off = std::max (off, std::fabs (std::log2 (e->centreNow (ch) / 500.0) - 5.0 * amt));
                off = std::max (off, std::fabs (std::log2 (e->centreNow (1 - ch) / 500.0)));
            }
    CHECK (off < 0.01, "CV Amount x 5 octaves x the source, on its own channel only (worst %.4f octaves off)", off);
    // held inside 8 Hz .. 20 kHz
    {
        Params p = still (RouteStereo, 16000.0f, 16.0f); p.cvSource[0] = p.cvSource[1] = CvSide; p.cvAmount[0] = 1.0f; p.cvAmount[1] = -1.0f;
        auto e = make (p, 44100.0); Out o;
        run (*e, 44100.0, 0.3, [] (long, float& l, float& r, float& sl, float& s2) { l = r = 0.1f; sl = s2 = 1.0f; }, o, 256, {}, {}, true);
        CHECK (e->centreNow (0) < 0.4501 * 44100.0 && e->centreNow (1) > 7.9, "the centre stays inside its limits (%.0f, %.1f Hz)", e->centreNow (0), e->centreNow (1));
    }
}

// ------------------------------------------------------------------------------------------------ 5. fast sweeps, clicks

static void testSweeps()
{
    // However fast the filters are swept they neither add nor lose energy: all wet, both channels swept +-5 octaves at
    // audio rate by the side chain, noise in: the energy out equals the energy in.
    double worst = 0.0, peak = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 3.0, 777.0, 6000.0 })
        {
            Params p = still (RouteSeries, 506.0f, 506.0f);
            p.cvSource[0] = p.cvSource[1] = CvSide; p.cvAmount[0] = 1.0f; p.cvAmount[1] = -1.0f;
            auto e = make (p, sr); Out o;
            auto g = std::make_shared<std::mt19937> (9);
            double in = 0.0;
            run (*e, sr, 10.5, [&, g] (long i, float& l, float& r, float& sl, float& s2)
            {
                std::uniform_real_distribution<float> u (-1.0f, 1.0f);
                l = r = i < (long) (10.0 * sr) ? u (*g) : 0.0f; in += (double) l * l;
                sl = s2 = i < (long) (10.0 * sr) ? (float) std::sin (2.0 * kPi * hz * (double) i / sr) : 0.0f;
            }, o, 256, {}, {}, true);
            double out = 0.0;
            for (float v : o.l) out += (double) v * v;
            worst = std::max (worst, std::fabs (10.0 * std::log10 (out / in)));
            peak = std::max (peak, peakOf (o.l, 0, o.l.size()));
        }
    CHECK (worst < 0.001, "swept +-5 octaves at up to 6 kHz: energy out = energy in (worst %.6f dB)", worst);
    std::printf ("sweeps: +-5 octaves at 3 Hz, 777 Hz and 6 kHz: energy out = energy in within %.6f dB (highest peak %.2f for noise peaking at 1)\n", worst, peak);

    // Clicks: a full 100 Hz sine while one control jumps to its other end and back every 100 ms. A click is a sudden edge,
    // which reaches far up the spectrum: so what is left above 5 kHz (four poles, 24 dB per octave) is measured. A jump of
    // 1% of full scale would leave -42 dB; the sine alone leaves less than -100 dB.
    const double sr = 48000.0;
    auto edge = [] (const std::vector<float>& v, double rate, size_t from)
    {
        const double k = 1.0 - std::exp (-2.0 * kPi * 5000.0 / rate);
        double z[4] = {}, m = 0.0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            double x = v[i];
            for (double& s : z) { s += k * (x - s); x -= s; }
            if (i > from) m = std::max (m, std::fabs (x));
        }
        return db (m);
    };
    auto roughness = [&] (Params p, const std::function<void (Params&, bool)>& flip, int every = 4800)
    {
        auto e = make (p, sr); Out o;
        run (*e, sr, 3.0, sine (sr, 100.0, 1.0f), o, 64, {}, [&, every] (long pos) { Params q = p; if (flip) flip (q, (pos / every) % 2 == 1); e->setParams (q); });
        return std::max (edge (o.l, sr, 4000), edge (o.r, sr, 4000));
    };
    struct Jump { const char* name; std::function<void (Params&, bool)> f; };
    const std::vector<Jump> jumps = {
        { "Phase 1", [] (Params& p, bool b) { p.phase[0] = b ? 1.0f : 0.0f; } },
        { "Phase 2", [] (Params& p, bool b) { p.phase[1] = b ? 1.0f : 0.0f; } },
        { "Poles", [] (Params& p, bool b) { p.poles1 = b ? OnePole : TwoPole; } },
        { "CV source 1", [] (Params& p, bool b) { p.cvSource[0] = b ? CvLfo2 : CvLfo1; } },
        { "CV source 2", [] (Params& p, bool b) { p.cvSource[1] = b ? CvOff : CvLfo2; } },
        { "CV Amount 1", [] (Params& p, bool b) { p.cvAmount[0] = b ? 1.0f : -1.0f; } },
        { "CV Amount 2", [] (Params& p, bool b) { p.cvAmount[1] = b ? 1.0f : -1.0f; } },
        { "LFO 1 shape", [] (Params& p, bool b) { p.lfoShape[0] = b ? ShapeSquare : ShapeSine; } },
        { "LFO 2 rate", [] (Params& p, bool b) { p.lfoRate[1] = b ? 1.0f : 0.0f; } },
        { "Mix", [] (Params& p, bool b) { p.mix = b ? 1.0f : 0.0f; } },
        { "Level", [] (Params& p, bool b) { p.level = b ? kLevelUnity : 0.0f; } },
    };
    double worstJump = -200.0;
    const char* worstName = "";
    for (int rt = 0; rt < kNumRoutings; ++rt)
        for (const auto& j : jumps)
        {
            Params p; p.routing = rt; p.level = kLevelUnity;
            const double m = roughness (p, j.f);
            if (m > worstJump) { worstJump = m; worstName = j.name; }
            if (rt == RouteSeries) std::printf ("  jump %-14s %.1f dB above 5 kHz\n", j.name, m);
        }
    for (int a = 0; a < kNumRoutings; ++a)
        for (int b = 0; b < kNumRoutings; ++b)
            if (a != b)
                for (int every : { 4800, 192 })                    // also far faster than one change needs
                {
                    Params p; p.level = kLevelUnity; p.phase[0] = 0.3f;
                    const double m = roughness (p, [a, b] (Params& q, bool f) { q.routing = f ? b : a; }, every);
                    if (m > worstJump) { worstJump = m; worstName = "Routing"; }
                }
    CHECK (worstJump < -60.0, "every control jumping from end to end: no click (worst %.1f dB above 5 kHz, %s)", worstJump, worstName);
    std::printf ("clicks: every control jumping end to end on a full 100 Hz sine: at most %.1f dB above 5 kHz (%s)\n", worstJump, worstName);

    // Fast automation: every 32 samples new random values for the sliders, amounts, Mix and Level, with notes
    double mx = 0.0, rough = -200.0;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::mt19937 g (5);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        Params p; auto e = make (p, rate); Out o;
        run (*e, rate, 8.0, sine (rate, 100.0, 1.0f), o, 32, {}, [&] (long)
        {
            p.phase[0] = u (g); p.phase[1] = u (g); p.cvAmount[0] = 2.0f * u (g) - 1.0f; p.cvAmount[1] = 2.0f * u (g) - 1.0f;
            p.mix = u (g); p.keys = u (g); p.level = 0.6f + 0.15f * u (g);
            if (u (g) < 0.05f) { p.routing = (int) (u (g) * 4.99f); p.poles1 = u (g) < 0.5f; p.cvSource[0] = (int) (u (g) * 3.99f); p.cvSource[1] = (int) (u (g) * 3.99f); }
            if (u (g) < 0.05f) { p.lfoRate[0] = u (g); p.lfoShape[0] = (int) (u (g) * 6.99f); p.lfoRate[1] = u (g); p.lfoShape[1] = (int) (u (g) * 6.99f); }
            if (u (g) < 0.1f) e->noteOn (24 + (int) (u (g) * 80.0f));
            e->setParams (p);
        });
        mx = std::max (mx, std::max (peakOf (o.l, 0, o.l.size()), peakOf (o.r, 0, o.r.size())));
        rough = std::max (rough, edge (o.l, rate, 4800));
    }
    CHECK (mx < 2.0 && rough < -60.0, "random automation of everything every 32 samples: bounded (%.2f) and smooth (%.1f dB above 5 kHz)", mx, rough);
    std::printf ("held random automation, every 32 samples, 44.1 to 192 kHz: peak %.2f, at most %.1f dB above 5 kHz\n", mx, rough);

    // silence in, silence out; and it recovers from a broken input
    {
        auto e = make (Params(), sr); Out o;
        run (*e, sr, 1.0, noise (1, 1.0f), o);
        o = {};
        run (*e, sr, 1.0, {}, o);
        CHECK (peakOf (o.l, 24000, 48000) < 1.0e-8, "silence in, silence out (%.2e)", peakOf (o.l, 24000, 48000));
        o = {};
        run (*e, sr, 0.01, [] (long i, float& l, float& r, float&, float&) { l = r = i == 100 ? NAN : 0.0f; }, o);
        o = {};
        run (*e, sr, 0.5, sine (sr, 200.0, 0.5f), o);
        CHECK (peakOf (o.l, 0, 24000) < 1.0, "one broken input sample does not stay (%.2f)", peakOf (o.l, 0, 24000));
    }
    // the side chain stands in for a silent track after 2 s, and gives way at once to the track
    {
        auto e = make (Params(), sr); Out o;
        auto sc = [sr] (long i, float& l, float& r, float& sl, float& s2) { l = r = i > 144000 ? 0.1f : 0.0f; sl = s2 = 0.5f * (float) std::sin (2.0 * kPi * 330.0 * (double) i / sr); };
        run (*e, sr, 1.0, sc, o, 256, {}, {}, true);
        CHECK (e->sidechainFeeding(), "a side chain with a track that has never played is heard at once");
        run (*e, sr, 3.0, sc, o, 256, {}, {}, true);
        CHECK (! e->sidechainFeeding(), "the track takes over when it plays");
    }
}

// ------------------------------------------------------------------------------------------------ 6. the first-load sound

static void testFirstLoad()
{
    const double sr = 48000.0;
    // pink noise, 12 s, in third-octave-like bands: how far each moves
    auto src = pink (3, 1.0f);
    std::vector<float> in;
    auto e = make (Params(), sr); Out o;
    run (*e, sr, 24.0, [&] (long i, float& l, float& r, float& a, float& b) { src (i, l, r, a, b); in.push_back (l); }, o);
    const double lvl = db (rmsOf (o.l, 48000, o.l.size()) / rmsOf (in, 48000, in.size()));
    // six tones at once, each one's level followed in 100 ms steps
    const double tones[6] = { 160.0, 320.0, 640.0, 1280.0, 2560.0, 5120.0 };
    auto e2 = make (Params(), sr); Out t;
    run (*e2, sr, 24.0, [&] (long i, float& l, float& r, float&, float&) { double v = 0; for (double f : tones) v += 0.1 * std::sin (2.0 * kPi * f * (double) i / sr); l = r = (float) v; }, t);
    int moving = 0, bands = 0;
    for (double f : tones)
    {
        ++bands;
        double lo = 99.0, hi = -99.0;
        for (size_t a = 0; a + 4800 <= t.l.size(); a += 4800)
        {
            Cx sum = 0.0;
            for (size_t i = 0; i < 4800; ++i) sum += (1.0 - std::cos (2.0 * kPi * (double) i / 4800.0)) * (double) t.l[a + i] * std::polar (1.0, -2.0 * kPi * f * (double) i / sr);
            const double d = db (std::abs (sum) / 2400.0 / 0.1);
            lo = std::min (lo, d); hi = std::max (hi, d);
        }
        if (hi - lo > 12.0) ++moving;
        std::printf ("first load: %.0f Hz moves between %.0f and %.0f dB\n", f, lo, hi);
    }
    CHECK (std::fabs (lvl) < 1.0, "first load: about as loud as the track (%.2f dB on pink noise)", lvl);
    CHECK (moving == bands, "first load: clearly moving, more than 12 dB around %d of %d frequencies", moving, bands);
    std::printf ("first load: %.2f dB on pink noise\n", lvl);
}

// ------------------------------------------------------------------------------------------------ 7. presets
// Test material for level matching, each at -18 dB RMS: pink noise, a drum loop and a bass line (120 bpm, deterministic;
// the same as Hashigo LPF's and Resona 0-47's).

static const int kBass[16] = { 28, 28, 40, 28, 31, 31, 33, 28, 28, 28, 40, 35, 33, 31, 28, 26 };

static std::vector<float> material (int which, double sr, double seconds)
{
    const long n = (long) (seconds * sr);
    std::vector<float> v ((size_t) n);
    std::mt19937 g (1234u + (unsigned) which);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    if (which == 0)
    {
        auto src = pink (77, 1.0f);
        for (long i = 0; i < n; ++i) { float l, r, a, b; src (i, l, r, a, b); v[(size_t) i] = l; }
    }
    else if (which == 1)
    {
        const double beat = 0.5;                                   // 120 bpm
        double hpX = 0.0, hpY = 0.0, kPh = 0.0;
        for (long i = 0; i < n; ++i)
        {
            const double t = (double) i / sr, inBeat = std::fmod (t, beat), in8 = std::fmod (t, beat * 0.5);
            const int beatNo = (int) (t / beat) % 4;
            double x = 0.0;
            if (beatNo == 0 || beatNo == 2) { kPh += (45.0 + 80.0 * std::exp (-inBeat / 0.03)) / sr; x += 0.9 * std::sin (2.0 * kPi * kPh) * std::exp (-inBeat / 0.18); }
            if (beatNo == 1 || beatNo == 3) x += (0.45 * u (g) + 0.3 * std::sin (2.0 * kPi * 185.0 * inBeat)) * std::exp (-inBeat / 0.09);
            const double hat = u (g);
            hpY = 0.95 * (hpY + hat - hpX); hpX = hat;
            x += 0.25 * hpY * std::exp (-in8 / 0.025);
            v[(size_t) i] = (float) x;
        }
    }
    else
    {
        double ph = 0.0, lp = 0.0;
        for (long i = 0; i < n; ++i)
        {
            const double t = (double) i / sr, step = 0.125;          // sixteenths
            const int k = (int) (t / step) % 16;
            const double hz = 440.0 * std::exp2 ((kBass[k] - 69) / 12.0), dt = hz / sr;
            ph += dt; if (ph >= 1.0) ph -= 1.0;
            double saw = 2.0 * ph - 1.0;                             // a band-limited saw (polyBLEP)
            if (ph < dt) { const double x = ph / dt; saw -= x + x - x * x - 1.0; }
            else if (ph > 1.0 - dt) { const double x = (ph - 1.0) / dt; saw -= x * x + x + x + 1.0; }
            const double env = std::exp (-std::fmod (t, step) / 0.09);
            lp += (1.0 - std::exp (-2.0 * kPi * 900.0 / sr)) * (saw * env - lp);
            v[(size_t) i] = (float) lp;
        }
    }
    const double r = rmsOf (v, 0, v.size());
    for (auto& x : v) x = (float) (x * std::pow (10.0, -18.0 / 20.0) / r);
    return v;
}

static double presetLevel (const Params& p, double sr, double each[3])
{
    double sum = 0.0;
    const double secs = 24.0;                                      // the LFOs are slow
    for (int m = 0; m < 3; ++m)
    {
        const auto in = material (m, sr, secs);
        auto e = make (p, sr);
        Out o;
        run (*e, sr, secs, [&] (long i, float& l, float& r, float&, float&) { l = r = in[(size_t) i]; }, o, 512, {},
             [&] (long pos) { e->setTransport (120.0, true, (double) pos / sr * 2.0); });
        const double pow = 0.5 * (std::pow (rmsOf (o.l, 48000, o.l.size()), 2.0) + std::pow (rmsOf (o.r, 48000, o.r.size()), 2.0));
        each[m] = db (std::sqrt (pow) / rmsOf (in, 48000, in.size()));
        sum += each[m];
    }
    return sum / 3.0;
}

static void testPresets (bool match)
{
    using namespace presets;
    double worst = 0.0;
    int matched = 0;
    for (int i = 0; i < kNumPresets; ++i)
    {
        double each[3];
        if (match)
        {
            Params p = presetBase (i); p.level = kLevelUnity;
            const double d = presetLevel (p, 48000.0, each);
            std::printf ("match %-30s Level %.1f dB\n", kInfo[i].name, -d);
            continue;
        }
        const double d = presetLevel (presetParams (i), 48000.0, each);
        std::printf ("preset %-30s %+.2f dB (pink %+.1f, drums %+.1f, bass %+.1f)\n", kInfo[i].name, d, each[0], each[1], each[2]);
        worst = std::max (worst, std::fabs (d));
        if (std::fabs (d) < 1.0) ++matched;
        // loud noise and notes: bounded
        auto e = make (presetParams (i), 48000.0); Out o; int k = 0;
        run (*e, 48000.0, 4.0, noise (3, 0.7f), o, 512, {}, [&] (long pos) { if (k++ % 20 == 0) e->noteOn (36 + k % 40); e->setTransport (128.0, true, (double) pos / 48000.0 * 128.0 / 60.0); });
        CHECK (std::max (peakOf (o.l, 0, o.l.size()), peakOf (o.r, 0, o.r.size())) < 3.5, "preset %s: bounded with loud noise and notes", kInfo[i].name);
    }
    if (match) return;
    CHECK (matched == kNumPresets, "presets level matched within 1 dB (%d of %d, worst %.2f)", matched, kNumPresets, worst);
    std::printf ("presets: %d of %d level matched within 1 dB (worst %.2f dB)\n", matched, kNumPresets, worst);
    // the four manual patches use the manual's routings
    CHECK (presetParams (1).routing == RouteCh1 && presetParams (2).routing == RouteParallel && presetParams (3).routing == RouteMonoToStereo
           && presetParams (4).routing == RouteStereo, "the manual's four patches use their own routings");
    for (int i = 2; i <= 4; ++i)
    {
        const Params p = presetParams (i);
        CHECK (p.poles1 == TwoPole && p.mix == 1.0f && p.cvSource[0] == CvLfo1 && p.cvSource[1] == CvLfo2 && p.lfoShape[0] == ShapeSine && p.lfoShape[1] == ShapeTriangle,
               "%s: 2-pole, no dry, sine into channel 1, triangle into channel 2, as the manual", kInfo[i].name);
    }
}

// ------------------------------------------------------------------------------------------------ 8. CPU

static void testCpu()
{
    const double sr = 48000.0;
    double worst = 0.0;
    for (int rt = 0; rt < kNumRoutings; ++rt)
    {
        double best = 1.0e9;                                       // the best of three runs: a busy computer is not the engine
        for (int again = 0; again < 3; ++again)
        {
        Params p; p.routing = rt; p.glide = 0.5f;
        p.cvSource[0] = CvSide; p.cvAmount[0] = 0.5f; p.cvAmount[1] = 0.5f;
        p.lfoShape[0] = p.lfoShape[1] = ShapeRandomSmooth; p.lfoRate[0] = p.lfoRate[1] = 0.9f;
        auto e = make (p, sr);
        std::vector<float> l (512), r (512), s (512), a (512), b (512);
        std::mt19937 g (1); std::uniform_real_distribution<float> u (-0.5f, 0.5f);
        for (int i = 0; i < 512; ++i) { l[(size_t) i] = u (g); r[(size_t) i] = u (g); s[(size_t) i] = u (g); }
        const int blocks = (int) (10.0 * sr / 512.0);
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < blocks; ++k)
        {
            p.phase[0] = (float) (k % 100) / 100.0f; p.mix = (float) (k % 37) / 37.0f;     // automation all the time
            e->setParams (p);
            if (k % 40 == 0) e->noteOn (40 + k % 30);
            e->process (l.data(), r.data(), s.data(), s.data(), a.data(), b.data(), 512);
        }
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0);
        }
        worst = std::max (worst, best);
    }
    std::printf ("ENGINE-CPU: worst case (stereo, both filters, audio-rate CV, an LFO, notes, automation), one core at 48 kHz: %.2f%% (limit 2%%)\n", worst);
    CHECK (worst < 2.0, "CPU under 2%% of one core: %.2f%%", worst);
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "--match") { testPresets (true); return 0; }
    testFlatAndPhase();
    testRoutings();
    testNotes();
    testModulation();
    testSweeps();
    testFirstLoad();
    testPresets (false);
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
