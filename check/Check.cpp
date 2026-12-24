// DualApfCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the one fixed in 0.1.0 (same ids, order, ranges, defaults, menu lists), so saved
//      projects and automation keep working. Anything added later must be at the end, version 2.
//   2. Saved projects: this version's state comes back exactly (with the zoom); a project saved by every earlier version
//      (from the golden lists) loads with every control as saved; missing controls get their defaults.
//   3. First load: the defaults make a clearly moving sound; Mix 0% with Level 0 dB gives the track back unchanged.
//   4. Hosting like Logic: mono, stereo and mono-to-stereo, every sample rate, odd block sizes, bypass, preparing again,
//      MIDI notes moving the filters, the side chain as a MIDI-controlled effect, no latency.
//   5. The panel: every zoom size; the title fits between its ornaments (measured, and in the drawn pixels, at five
//      sizes); every text it draws fits and touches no other (also every value over its whole range, every menu entry,
//      every routing, every preset); no two controls overlap; the dimming rules; the fixed artwork is a stored picture;
//      the live update is much lighter than drawing the whole panel.
//   6. Heavy random automation of every control stays finite and bounded.
//   7. CPU of the whole plugin layer (information).
//   8. Presets: Logic's list and the panel's are the same; Init is the first load; the chosen preset is saved.
//   9. Logic's tempo reaches the synced LFOs (a play head like Logic's, at 120 and 90 bpm).
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes pictures of the
// panel; "--write-golden" writes the 0.1.0 control list (once, for the first build).

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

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
using Proc = DualApfAudioProcessor;

static std::vector<juce::RangedAudioParameter*> allParams (Proc& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}
static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (Proc& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}

// Runs the processor like Logic does: main input (mono or stereo), side chain (optional), stereo or mono output, MIDI.
// A play head like Logic's: a tempo, playing or not, and the place in beats (moved on by the runner).
struct FakePlayHead : public juce::AudioPlayHead
{
    juce::AudioPlayHead::PositionInfo info;
    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return info; }
};

struct Runner
{
    Proc proc;
    double rate;
    int inCh, outCh;
    bool side;
    std::vector<float> outL, outR;

    Runner (double sr, int inChannels = 2, int outChannels = 2, bool sideChain = false, int block = 512)
        : rate (sr), inCh (inChannels), outCh (outChannels), side (sideChain)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (inCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.inputBuses.add (side ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
        layout.outputBuses.add (outCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        const bool ok = proc.setBusesLayout (layout);
        CHECK (ok, "the layout %d in (side chain %d) -> %d out is accepted", inCh, (int) side, outCh);
        proc.setRateAndBufferSizeDetails (sr, block);
        proc.prepareToPlay (sr, block);
    }

    // in (i, l, r, sl, sr): the input and side chain at absolute sample i. notes: MIDI to add to a block (offset, message).
    void run (double seconds, const std::function<void (long, float&, float&, float&, float&)>& in, int block = 512,
              const std::function<void (long, juce::MidiBuffer&, int)>& midiFor = {}, bool bypassed = false,
              const std::function<void (long)>& before = {})
    {
        const long total = (long) (seconds * rate);
        const int chans = std::max (inCh + (side ? 2 : 0), outCh);
        juce::AudioBuffer<float> buf (chans, block);
        long done = 0;
        while (done < total)
        {
            const int n = (int) std::min<long> (block, total - done);
            if (before) before (done);
            buf.setSize (chans, n, false, false, true);
            buf.clear();
            const long start = (long) outL.size();
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0, sl = 0, sr = 0;
                if (in) in (start + i, l, r, sl, sr);
                buf.setSample (0, i, inCh == 1 ? 0.5f * (l + r) : l);
                if (inCh == 2) buf.setSample (1, i, r);
                if (side) { buf.setSample (inCh, i, sl); buf.setSample (inCh + 1, i, sr); }
            }
            juce::MidiBuffer midi;
            if (midiFor) midiFor (start, midi, n);
            if (bypassed) proc.processBlockBypassed (buf, midi);
            else proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                outL.push_back (buf.getSample (0, i));
                outR.push_back (buf.getSample (outCh == 1 ? 0 : 1, i));
            }
            done += n;
        }
    }
    bool finite (double limit, double& mx) const
    {
        mx = 0.0;
        for (size_t i = 0; i < outL.size(); ++i)
        {
            if (! std::isfinite (outL[i]) || ! std::isfinite (outR[i])) return false;
            mx = std::max (mx, (double) std::max (std::fabs (outL[i]), std::fabs (outR[i])));
        }
        return mx < limit;
    }
};

using In = std::function<void (long, float&, float&, float&, float&)>;
static In tone (double sr, double hz, float amp)
{
    return [=] (long i, float& l, float& r, float&, float&) { l = r = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr); };
}
static In noiseIn (unsigned seed, float amp)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [=] (long, float& l, float& r, float&, float&) { std::uniform_real_distribution<float> u (-amp, amp); l = u (*g); r = u (*g); };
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
    for (size_t i = a; i < b; ++i) m = std::max (m, (double) std::fabs (v[i]));
    return m;
}
static double amplitudeAt (const std::vector<float>& v, size_t a, size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}

// ------------------------------------------------------------------------------------------------ 1. the control list

// A value written the same on every computer (4 decimals; the last float digit and "-0" differ between compilers).
static juce::String tidy (float v)
{
    double r = std::round ((double) v * 10000.0) / 10000.0;
    if (r == 0.0) r = 0.0;
    return juce::String (r, 4);
}

static juce::StringArray dumpLayout (Proc& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << tidy (p->convertFrom0to1 (p->getDefaultValue()));
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static juce::Array<juce::File> goldenFiles (const juce::File& dir)
{
    auto files = dir.findChildFiles (juce::File::findFiles, false, "layout-*.txt");
    files.sort();
    return files;
}

static void testControlList (Proc& proc, const juce::File& goldenDir, bool writeGolden)
{
    const auto now = dumpLayout (proc);
    const juce::File first = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (writeGolden)
    {
        first.replaceWithText (now.joinIntoString ("\n") + "\n");
        std::printf ("wrote %s (%d controls)\n", first.getFullPathName().toRawUTF8(), now.size());
        return;
    }
    CHECK (first.existsAsFile(), "the 0.1.0 control list is stored");
    CHECK (now.size() == DaParams::kNumControls, "%d controls", now.size());
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        CHECK (now.size() >= old.size(), "%s: control count %d is smaller than the shipped %d", f.getFileName().toRawUTF8(), now.size(), old.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, f.getFileName().toRawUTF8(), old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%s: %d of %d controls identical (ids, order, version, range, default, menus)", f.getFileName().toRawUTF8(), same, old.size());
        for (int i = old.size(); i < now.size(); ++i)
            CHECK (! now[i].contains (" v1 "), "control added after %s must be version 2 or later: %s", f.getFileName().toRawUTF8(), now[i].toRawUTF8());
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, f.getFileName().toRawUTF8());
    }
    // the identifiers are plain (no hyphens, accents or spaces)
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "plain id: %s", p->paramID.toRawUTF8());
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (Proc& a, Proc& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-5f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pb[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    {
        Proc a;
        std::mt19937 g (31);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        Proc b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
            CHECK (xml->hasTagName ("Parameters") && xml->getNumChildElements() == DaParams::kNumControls, "state layout: %d entries", xml->getNumChildElements());
    }
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        const juce::String version = f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("layout-", false, false);
        Proc source;
        std::mt19937 g ((unsigned) version.hashCode());
        juce::XmlElement xml ("Parameters");
        xml.setAttribute ("pluginVersion", version);
        auto ps = allParams (source);
        for (int i = 0; i < old.size() && i < (int) ps.size(); ++i)
        {
            setReal (ps[(size_t) i], ps[(size_t) i]->convertFrom0to1 (std::uniform_real_distribution<float> (0.0f, 1.0f) (g)));
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", ps[(size_t) i]->paramID);
            e->setAttribute ("value", (double) realValue (ps[(size_t) i]));
        }
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        const juce::String what = "project saved by " + version;
        compareAll (source, loaded, what.toRawUTF8());
        CHECK (loaded.getZoom() == Proc::kDefaultZoom, "%s: default zoom", what.toRawUTF8());
    }
    {
        juce::XmlElement xml ("Parameters");
        auto* e = xml.createNewChildElement ("PARAM"); e->setAttribute ("id", "level"); e->setAttribute ("value", 0.25);
        auto* u = xml.createNewChildElement ("PARAM"); u->setAttribute ("id", "somethingElse"); u->setAttribute ("value", 3.0);
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (xml, block);
        Proc loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (std::fabs (realValue (param (loaded, "level")) - 0.25f) < 1e-6f, "the saved control comes back");
        CHECK (std::fabs (realValue (param (loaded, "phase1")) - da::Params().phase[0]) < 1e-6f && realValue (param (loaded, "routing")) == (float) da::RouteSeries,
               "missing controls get their defaults");
    }
}

// ------------------------------------------------------------------------------------------------ 3. first load

static void testDefaults()
{
    // a 640 Hz tone in, 12 s: the notches pass over it
    Runner r (48000.0);
    r.run (12.0, tone (48000.0, 640.0, 0.3f));
    double lo = 9.0, hi = 0.0;
    for (size_t a = 4800; a + 4800 <= r.outL.size(); a += 4800) { const double v = rmsOf (r.outL, a, a + 4800); lo = std::min (lo, v); hi = std::max (hi, v); }
    const double move = 20.0 * std::log10 (hi / std::max (lo, 1.0e-9));
    CHECK (move > 15.0, "first load: a 640 Hz tone clearly moves (%.0f dB)", move);
    std::printf ("first load: a 640 Hz tone moves by %.0f dB\n", move);
    // Mix 0%, Level 0 dB: unchanged and with no delay
    Runner d (48000.0);
    setReal (param (d.proc, DaParams::mix), 0.0f);
    setReal (param (d.proc, DaParams::level), da::kLevelUnity);
    d.proc.prepareToPlay (48000.0, 512);
    d.run (0.5, noiseIn (6, 0.5f));
    auto again = noiseIn (6, 0.5f);
    int diff = 0;
    for (size_t i = 0; i < d.outL.size(); ++i) { float a, b, c, e; again ((long) i, a, b, c, e); if (a != d.outL[i] || b != d.outR[i]) ++diff; }
    CHECK (diff == 0 && d.proc.getLatencySamples() == 0, "Mix 0%% and Level 0 dB: the track unchanged, no latency (%d samples differ)", diff);
}

// ------------------------------------------------------------------------------------------------ 4. hosting like Logic

static void testHosting()
{
    struct L { int in, out; };
    for (const L l : { L { 1, 1 }, L { 1, 2 }, L { 2, 2 } })
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            Runner r (sr, l.in, l.out);
            std::mt19937 g ((unsigned) sr + (unsigned) (l.in * 3 + l.out));
            std::uniform_int_distribution<int> u (1, 4096);
            const long total = (long) (1.5 * sr);
            long done = 0;
            while (done < total)
            {
                const int n = (int) std::min<long> (u (g), total - done);
                r.run ((double) n / sr + 0.1 / sr, tone (sr, 330.0, 0.4f), n, [] (long start, juce::MidiBuffer& m, int len)
                {
                    if (start % 7 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + (int) (start % 24), (juce::uint8) 100), len / 2);
                });
                done += n;
            }
            double mx;
            CHECK (r.finite (2.0, mx) && mx > 0.05, "%d in -> %d out at %.0f Hz, odd block sizes, notes: sound, and finite (max %.2f)", l.in, l.out, sr, mx);
        }

    // On a mono track with a mono output, Mono to stereo and Stereo are the same sound as Parallel
    {
        std::vector<float> first;
        for (int rt : { (int) da::RouteParallel, (int) da::RouteMonoToStereo, (int) da::RouteStereo })
        {
            Runner r (48000.0, 1, 1);
            setReal (param (r.proc, DaParams::routing), (float) rt);
            setReal (param (r.proc, DaParams::mix), 1.0f);
            r.proc.prepareToPlay (48000.0, 512);
            r.run (0.5, noiseIn (3, 0.4f));
            if (first.empty()) { first = r.outL; continue; }
            double d = 0.0;
            for (size_t i = 0; i < first.size(); ++i) d = std::max (d, (double) std::fabs (first[i] - r.outL[i]));
            CHECK (d < 1.0e-5, "a mono track: routing %d sounds as Parallel (%.2e)", rt, d);
        }
    }
    // Mono in, stereo out: Mono to stereo gives two different sides
    {
        Runner r (48000.0, 1, 2);
        r.proc.setCurrentProgram (3);
        r.run (1.0, noiseIn (3, 0.4f));
        double d = 0.0;
        for (size_t i = 0; i < r.outL.size(); ++i) d += std::fabs (r.outL[i] - r.outR[i]);
        CHECK (d / (double) r.outL.size() > 0.01, "mono in, stereo out: two different sides (%.3f)", d / (double) r.outL.size());
    }

    // Logic's bypass and preparing again
    {
        Runner r (48000.0);
        r.run (0.5, tone (48000.0, 200.0, 0.5f));
        r.run (0.5, tone (48000.0, 200.0, 0.5f), 512, {}, true);
        r.proc.prepareToPlay (96000.0, 256);
        r.rate = 96000.0;
        r.run (0.5, tone (96000.0, 200.0, 0.5f), 256);
        double mx;
        CHECK (r.finite (2.0, mx), "bypass and a new sample rate: finite (max %.2f)", mx);
    }

    // A MIDI note moves both filters, from where it is in the block; the side chain's audio is heard (no track audio):
    // this is a MIDI-controlled effect in Logic
    {
        Runner r (48000.0, 2, 2, true);
        for (auto* id : { DaParams::cv1Source, DaParams::cv2Source }) setReal (param (r.proc, id), 0.0f);
        r.proc.prepareToPlay (48000.0, 512);
        In sc = [] (long i, float& l, float& rr, float& sl, float& sr) { l = rr = 0.0f; sl = sr = 0.3f * (float) std::sin (2.0 * kPi * 300.0 * (double) i / 48000.0); };
        r.run (0.5, sc);
        const double f1 = r.proc.getEngine().centreNow (0), f2 = r.proc.getEngine().centreNow (1);
        r.run (0.5, sc, 512, [] (long s, juce::MidiBuffer& m, int len) { if (s >= 24000 && s < 24000 + len) m.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 100); });
        CHECK (std::fabs (r.proc.getEngine().centreNow (0) / f1 - 2.0) < 0.01 && std::fabs (r.proc.getEngine().centreNow (1) / f2 - 2.0) < 0.01,
               "a note an octave above middle C moves both filters an octave (%.3f, %.3f)", r.proc.getEngine().centreNow (0) / f1, r.proc.getEngine().centreNow (1) / f2);
        CHECK (r.proc.getEngine().sidechainFeeding() && rmsOf (r.outL, 24000, 48000) > 0.02, "the side chain stands in for the silent track, and is heard (%.3f)", rmsOf (r.outL, 24000, 48000));
    }
}

// ------------------------------------------------------------------------------------------------ 5. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}

// Draws the whole panel once with the text recorder on; checks every text fits the panel and touches no other.
static int checkTexts (Proc& proc, const char* state)
{
    std::vector<DaStyle::DrawnText> rec;
    DaStyle::textRecorder() = &rec;
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<DualApfAudioProcessorEditor*> (ed.get());
        e->getPanel().refresh();
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::Graphics g (img);
        ed->paintEntireComponent (g, true);
    }
    DaStyle::textRecorder() = nullptr;
    int bad = 0;
    for (size_t i = 0; i < rec.size(); ++i)
    {
        const auto& a = rec[i];
        if (a.text.trim().isEmpty()) continue;
        if (a.box.getX() < 2.0f || a.box.getRight() > DaStyle::panelW - 2.0f || a.box.getY() < 2.0f || a.box.getBottom() > DaStyle::panelH - 2.0f)
        {
            if (++bad < 6) std::printf ("  %s: text \"%s\" leaves the panel\n", state, a.text.toRawUTF8());
        }
        for (size_t j = i + 1; j < rec.size(); ++j)
            if (rec[j].text.trim().isNotEmpty() && a.box.expanded (0.5f).intersects (rec[j].box) && ! (a.box == rec[j].box && a.text == rec[j].text))
                if (++bad < 12)
                    std::printf ("  %s: \"%s\" (%.1f,%.1f %.1fx%.1f) touches \"%s\" (%.1f,%.1f %.1fx%.1f)\n", state, a.text.toRawUTF8(),
                                 a.box.getX(), a.box.getY(), a.box.getWidth(), a.box.getHeight(), rec[j].text.toRawUTF8(),
                                 rec[j].box.getX(), rec[j].box.getY(), rec[j].box.getWidth(), rec[j].box.getHeight());
    }
    CHECK (bad == 0 && rec.size() > 50, "%s: all %zu texts drawn fit the panel and none touches another (%d problems)", state, rec.size(), bad);
    return (int) rec.size();
}

static void testPanel()
{
    using namespace DaStyle;
    const float tw = titleWidth();
    CHECK (tw > 60.0f && tw <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", tw, titleRight - titleLeft);
    std::printf ("title \"DUAL-APF\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);

    for (int z = 0; z < Proc::kNumZooms; ++z)
    {
        Proc proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = Proc::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn between its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    Proc proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<DualApfAudioProcessorEditor*> (edBase.get());
    CHECK (ed != nullptr, "the panel opens");
    if (ed == nullptr) return;
    auto& panel = ed->getPanel();

    // No two controls overlap; every control of the list is on the panel
    {
        std::vector<juce::Component*> cs;
        for (auto* c : panel.getChildren()) if (c != &panel.getBackdrop()) cs.push_back (c);
        int overlaps = 0;
        for (size_t i = 0; i < cs.size(); ++i)
            for (size_t j = i + 1; j < cs.size(); ++j)
                if (cs[i]->getBounds().intersects (cs[j]->getBounds()))
                    if (++overlaps < 5) std::printf ("  %s overlaps %s\n", cs[i]->getComponentID().toRawUTF8(), cs[j]->getComponentID().toRawUTF8());
        CHECK (overlaps == 0 && cs.size() == DaParams::kNumControls + 2, "no two of the %zu controls overlap (%d overlaps)", cs.size(), overlaps);
        int outside = 0;
        for (auto* c : cs) if (! juce::Rectangle<int> (0, 0, panelW, panelH).contains (c->getBounds())) ++outside;
        CHECK (outside == 0, "every control is inside the panel");
        int missing = 0;
        for (auto* p : allParams (proc)) if (findById (panel, p->paramID) == nullptr && ++missing < 5) std::printf ("  %s is not on the panel\n", p->paramID.toRawUTF8());
        CHECK (missing == 0, "every control of the list is on the panel (%d missing)", missing);
    }

    using namespace DaParams;
    auto live = [&] (const char* id) { auto* c = findById (panel, id); return c != nullptr && c->isEnabled(); };
    auto countLive = [&] (std::initializer_list<const char*> ids) { int n = 0; for (auto* id : ids) n += live (id) ? 1 : 0; return n; };
    // The controls that do something are live; those that do nothing now are dimmed
    {
        int all = 0;
        for (auto* p : allParams (proc)) all += live (p->paramID.toRawUTF8()) ? 1 : 0;
        CHECK (all == kNumControls && live ("zoom") && live ("preset"), "first load: every control does something, and is live (%d of %d)", all, kNumControls);
        setReal (param (proc, routing), (float) da::RouteCh1);
        panel.refresh();
        CHECK (countLive ({ phase2, cv2Source, cv2Amount, lfo2Rate, lfo2Shape, lfo2Sync }) == 0 && countLive ({ phase1, poles1, cv1Source, cv1Amount, lfo1Rate }) == 5,
               "Channel 1: channel 2 and its LFO are dimmed");
        setReal (param (proc, routing), (float) da::RouteStereo);
        setReal (param (proc, cv1Source), (float) da::CvLfo2);
        setReal (param (proc, cv2Source), (float) da::CvOff);
        setReal (param (proc, keys), 0.0f);
        panel.refresh();
        CHECK (countLive ({ lfo1Rate, lfo1Shape, lfo1Sync, cv2Amount, glide }) == 0 && countLive ({ lfo2Rate, lfo2Shape, lfo2Sync, cv1Amount, phase2, cv2Source }) == 6,
               "an unused LFO, the Amount of a CV that is Off, and Glide with Keys at 0 are dimmed");
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (p->getDefaultValue());
        panel.refresh();
    }
    // Poles: clicking a row chooses it
    {
        auto* sw = dynamic_cast<DaSegments*> (findById (panel, poles1));
        CHECK (sw != nullptr && sw->selectedIndex() == da::TwoPole, "Poles shows 2-pole at first load");
        auto click = [&] (float y)
        {
            const juce::Point<float> at (20.0f, y);
            const auto now = juce::Time::getCurrentTime();
            sw->mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                             sw, sw, now, at, now, 1, false));
        };
        if (sw != nullptr)
        {
            click (9.0f);
            CHECK (proc.readParams().poles1 == da::OnePole && sw->selectedIndex() == da::OnePole, "a click on 1-POLE chooses it");
            click (27.0f);
            CHECK (proc.readParams().poles1 == da::TwoPole && sw->selectedIndex() == da::TwoPole, "a click on 2-POLE chooses it");
        }
    }

    // The fixed artwork is stored as a picture
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");

    // Every knob's value text fits its room over the whole range
    {
        int tooWide = 0;
        float widest = 0.0f;
        for (const auto& k : DualApfPanel::knobInfo())
        {
            if (k.room <= 0.0f) continue;
            auto* p = param (proc, k.id);
            juce::StringArray texts;
            for (int i = 0; i <= 200; ++i) texts.add (p->getText ((float) i / 200.0f, 100));
            const juce::String id (k.id);
            if (id == lfo1Rate || id == lfo2Rate) for (const char* d : da::kDivisionNames) texts.add (d);
            for (const auto& t : texts)
            {
                const bool big = k.r > 20.0f;
                const float tw2 = textWidth (t, big ? 10.0f : 9.5f, false, big ? 0.6f : 0.4f);
                widest = std::max (widest, tw2 / k.room);
                if (tw2 > k.room && ++tooWide < 5) std::printf ("  %s: \"%s\" is %.1f wide, room %.0f\n", k.id, t.toRawUTF8(), tw2, k.room);
            }
        }
        CHECK (tooWide == 0, "every knob's value fits its room over its whole range (%d too wide; fullest %.0f%%)", tooWide, widest * 100.0f);
        int uncovered = 0;
        for (const auto& k : DualApfPanel::knobInfo())
        {
            if (k.room <= 0.0f) continue;
            const bool big = k.r > 20.0f;
            const auto f = font (big ? 10.0f : 9.5f, false, big ? 0.6f : 0.4f);
            juce::Rectangle<float> box;
            {
                const float y = big ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
                box = { k.x - k.room * 0.5f, y - 8.0f, k.room, 10.0f };
            }
            if (! DualApfPanel::valueArea (k).toFloat().contains (box) && ++uncovered < 5) std::printf ("  %s: its value's area does not hold it\n", k.id);
        }
        CHECK (uncovered == 0, "every knob's value is redrawn (when it changes) over all of its room (%d not)", uncovered);
        float faderWidest = 0.0f;
        for (int i = 0; i <= 200; ++i) faderWidest = std::max (faderWidest, textWidth (phaseText ((float) i / 200.0f), 10.0f, false, 0.6f));
        CHECK (faderWidest + 4.0f < (float) DualApfPanel::faderValueArea (0).getWidth(), "the Phase faders' values fit their areas (%.1f)", faderWidest);
    }
    // Every menu entry fits its pill
    {
        int tooWide = 0, entries = 0;
        for (auto* m : panel.getMenus())
            for (int i = 0; i < m->numEntries(); ++i)
            {
                ++entries;
                const float tw2 = widthOf (m->shownTextFor (i), m->menuFont());
                if (tw2 > m->textRoom() && ++tooWide < 12)
                    std::printf ("  menu %s: \"%s\" is %.1f wide, room %.1f\n", m->getComponentID().toRawUTF8(), m->shownTextFor (i).toRawUTF8(),
                                 tw2, m->textRoom());
            }
        CHECK (tooWide == 0, "all %d menu entries fit their pills (%d too wide)", entries, tooWide);
    }

    // Every text drawn fits and touches no other: first load, and busy states
    {
        Proc fresh;
        const int n = checkTexts (fresh, "first load");
        std::printf ("panel texts: %d drawn at first load\n", n);
    }
    // every routing, with the sliders at both ends, both pole settings, and every way the LFOs can be patched
    {
        const int before = failures;
        int states = 0;
        for (int rt = 0; rt < da::kNumRoutings; ++rt)
            for (int c1 = 0; c1 < da::kNumCvSources; ++c1)
                for (int c2 = 0; c2 < da::kNumCvSources; ++c2)
                {
                    Runner r (48000.0, 2, 2, true);
                    auto& p = r.proc;
                    const bool odd = (c1 + c2) % 2 != 0;
                    setReal (param (p, routing), (float) rt);
                    setReal (param (p, cv1Source), (float) c1);
                    setReal (param (p, cv2Source), (float) c2);
                    setReal (param (p, phase1), odd ? 1.0f : 0.0f);
                    setReal (param (p, phase2), odd ? 0.0f : 1.0f);
                    setReal (param (p, poles1), odd ? 0.0f : 1.0f);
                    setReal (param (p, cv1Amount), -1.0f);
                    setReal (param (p, cv2Amount), odd ? 1.0f : -1.0f);
                    setReal (param (p, glide), 1.0f);
                    setReal (param (p, lfo1Sync), 1.0f);
                    setReal (param (p, lfo1Rate), 0.43f);
                    setReal (param (p, lfo2Rate), 1.0f);
                    setReal (param (p, level), odd ? 0.0f : 0.3f);
                    p.prepareToPlay (48000.0, 512);
                    r.run (0.05, noiseIn (2, 0.5f));
                    checkTexts (p, (juce::String ("routing ") + juce::String (rt) + ", CV " + juce::String (c1) + " and " + juce::String (c2)).toRawUTF8());
                    ++states;
                }
        std::printf ("panel texts: %d combinations of routing and CV, %d with problems\n", states, failures - before);
    }

    // every preset's panel (its lines in the Presets section, its controls lit or dimmed), with notes playing
    {
        int ok = 0;
        for (int i = 0; i < da::presets::kNumPresets; ++i)
        {
            Runner r (48000.0);
            r.proc.setCurrentProgram (i);
            r.run (0.3, noiseIn (4, 0.4f), 512, [] (long s, juce::MidiBuffer& m, int) { if (s == 0) m.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 110), 0); });
            const int before = failures;
            checkTexts (r.proc, (juce::String ("preset ") + da::presets::kInfo[i].name).toRawUTF8());
            const auto f = DaStyle::font (9.5f);
            const auto& info = da::presets::kInfo[i];
            for (const char* line : { info.line1, info.line2, info.line3 })
                CHECK (597.0f + DaStyle::widthOf (juce::String (juce::CharPointer_UTF8 (line)), f) < 756.0f, "preset %s: its line \"%s\" fits the Presets frame", info.name, line);
            if (failures == before) ++ok;
        }
        CHECK (ok == da::presets::kNumPresets, "every preset's panel draws cleanly (%d of %d)", ok, da::presets::kNumPresets);
    }

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.shownText() == "100%", "Zoom menu: %d entries, shows %s", zoom.getNumItems(), zoom.shownText().toRawUTF8());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ presets

static void testPresets()
{
    using namespace DaParams;
    Proc proc;
    CHECK (proc.getNumPrograms() == 10 && proc.getNumPrograms() == da::presets::kNumPresets && proc.getProgramName (0) == "Init",
           "Logic's preset list: %d presets, Init first", proc.getNumPrograms());
    {
        // Logic's list and the panel's are the same, in the same order
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* panelMenu = dynamic_cast<DaMenu*> (findById (*ed, "preset"));
        int same = 0;
        for (int i = 0; panelMenu != nullptr && i < proc.getNumPrograms(); ++i)
            if (panelMenu->getItemText (i) == proc.getProgramName (i)) ++same;
        CHECK (panelMenu != nullptr && same == proc.getNumPrograms() && panelMenu->getNumItems() == proc.getNumPrograms(),
               "the panel's preset menu lists Logic's presets (%d of %d the same)", same, proc.getNumPrograms());
        // every preset sets every control, and comes back after saving
        int right = 0;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
        {
            Proc x, z;
            std::mt19937 g (12u + (unsigned) i);
            for (auto* p : allParams (x)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            x.setCurrentProgram (i);
            z.setCurrentProgram (i);
            auto px = allParams (x), pz = allParams (z);
            int differ = 0;
            for (size_t k = 0; k < px.size(); ++k) if (std::fabs (px[k]->getValue() - pz[k]->getValue()) > 1.0e-5f) ++differ;
            const auto s = x.readParams();
            const auto want = da::presets::presetParams (i);
            juce::MemoryBlock block;
            x.getStateInformation (block);
            Proc y;
            y.setStateInformation (block.getData(), (int) block.getSize());
            if (differ == 0 && y.getCurrentProgram() == i && s.routing == want.routing && std::fabs (s.phase[0] - want.phase[0]) < 1e-4f && std::fabs (s.phase[1] - want.phase[1]) < 1e-4f
                && std::fabs (s.level - want.level) < 1e-4f && std::fabs (s.mix - want.mix) < 1e-4f && s.cvSource[0] == want.cvSource[0] && s.cvSource[1] == want.cvSource[1])
                ++right;
            else std::printf ("  preset %d %s: not as written (%d controls left over)\n", i, da::presets::kInfo[i].name, differ);
        }
        CHECK (right == proc.getNumPrograms(), "every preset sets every control and is saved with the project (%d of %d)", right, proc.getNumPrograms());
    }
    Proc a;
    a.setCurrentProgram (0);
    Proc d;
    compareAll (d, a, "Init against the first load");
    juce::MemoryBlock block;
    a.getStateInformation (block);
    Proc b;
    b.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (b.getCurrentProgram() == 0, "the chosen preset is saved with the project (%d)", b.getCurrentProgram());
}

// ------------------------------------------------------------------------------------------------ Logic's tempo

static void testTransport()
{
    // Bar Sweep (LFO 1, a triangle one bar long) with a play head like Logic's: how often the triangle crosses zero upwards
    // in 8.5 s: at 120 bpm a bar is 2 s, at 90 bpm 2.67 s
    for (const double bpm : { 120.0, 90.0 })
    {
        Runner r (48000.0);
        FakePlayHead head;
        head.info.setBpm (bpm);
        head.info.setIsPlaying (true);
        head.info.setPpqPosition (0.0);
        r.proc.setPlayHead (&head);
        r.proc.setCurrentProgram (7);
        int ups = 0;
        float prev = 1.0f;
        r.run (8.5, tone (48000.0, 200.0, 0.3f), 480, {}, false, [&] (long done)
        {
            const float v = r.proc.getEngine().lfoNow (0);
            if (prev < 0.0f && v >= 0.0f) ++ups;
            prev = v;
            head.info.setPpqPosition ((double) done / 48000.0 * bpm / 60.0);
        });
        const int want = bpm > 100.0 ? 4 : 3;
        CHECK (ups == want, "Logic's tempo reaches the synced LFO: Bar Sweep at %.0f bpm starts %d new bars in 8.5 s (%d)", bpm, ups, want);
        std::printf ("transport: Bar Sweep starts %d new bars at %.0f bpm in 8.5 s\n", ups, bpm);
        r.proc.setPlayHead (nullptr);
    }
}

// ------------------------------------------------------------------------------------------------ drawing cost

static void testDrawingCost()
{
    Runner r (48000.0);
    r.run (2.0, noiseIn (4, 0.4f));
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (r.proc.createEditor());
        auto* ed = dynamic_cast<DualApfAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = Proc::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> liveR;
        for (const auto& a : DualApfPanel::liveAreas())
            liveR.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (liveR);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms (limit 8 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 6. automation, 7. CPU

static void testAutomation()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Runner r (sr, 2, 2, true);
        std::mt19937 g (77u + (unsigned) sr);
        auto ps = allParams (r.proc);
        r.run (20.0, [sr] (long i, float& l, float& rr, float& sl, float& s2)
        {
            l = 0.5f * (float) std::sin (2.0 * kPi * 110.0 * i / sr); rr = 0.5f * (float) std::sin (2.0 * kPi * 147.0 * i / sr);
            sl = s2 = 0.4f * (float) std::sin (2.0 * kPi * 60.0 * i / sr);
        }, 512, [&] (long start, juce::MidiBuffer& m, int len)
        {
            if (start % 3 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 30 + (int) (start % 60), (juce::uint8) 90), len / 3);
            if (start % 5 == 0) m.addEvent (juce::MidiMessage::noteOff (1, 30 + (int) (start % 60)), len / 2);
        }, false, [&] (long)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 7) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        });
        double mx;
        CHECK (r.finite (12.0, mx), "heavy automation of every control and notes for 20 s at %.0f Hz: finite and bounded (max %.2f)", sr, mx);
        std::printf ("heavy automation, every control, %.0f Hz: max output %.2f\n", sr, mx);
    }
}

static void testCpu()
{
    Runner r (48000.0);
    const auto t0 = std::chrono::steady_clock::now();
    r.run (10.0, noiseIn (1, 0.5f));
    const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0;
    std::printf ("plugin cpu, first load, 48 kHz stereo, 512 block: %.2f%% of one core (includes this test's own bookkeeping)\n", pct);
    CHECK (pct < 5.0, "plugin CPU %.2f%%", pct);
}

// ------------------------------------------------------------------------------------------------ pictures of the panel

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (Proc& proc, const char* name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (auto* e = dynamic_cast<DualApfAudioProcessorEditor*> (editor.get())) e->getPanel().refresh();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    using namespace DaParams;
    {
        Runner r (48000.0);
        r.run (1.3, noiseIn (8, 0.4f));
        shoot (r.proc, "panel-first-load-100.png");
        r.proc.setZoom (0); shoot (r.proc, "panel-zoom-75.png");
        r.proc.setZoom (4); shoot (r.proc, "panel-zoom-200.png");
    }
    const char* names[da::kNumRoutings] = { "channel-1-1-pole", "parallel", "series", "mono-to-stereo", "stereo" };
    for (int rt = 0; rt < da::kNumRoutings; ++rt)
    {
        Runner r (48000.0);
        setReal (param (r.proc, routing), (float) rt);
        if (rt == da::RouteCh1) setReal (param (r.proc, poles1), 0.0f);
        if (rt == da::RouteParallel) { setReal (param (r.proc, cv1Source), (float) da::CvLfo2); setReal (param (r.proc, cv2Source), (float) da::CvLfo1); }
        if (rt == da::RouteMonoToStereo) setReal (param (r.proc, cv2Source), (float) da::CvLfo1);
        if (rt == da::RouteStereo) setReal (param (r.proc, cv1Source), (float) da::CvLfo2);
        r.run (1.0, noiseIn (8, 0.4f));
        shoot (r.proc, (juce::String ("panel-routing-") + names[rt] + ".png").toRawUTF8());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    bool writeGolden = false;
    juce::File goldenDir (DUALAPF_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }

    {
        Proc proc;
        testControlList (proc, goldenDir, writeGolden);
    }
    if (writeGolden) return 0;

    testSavedProjects (goldenDir);
    testDefaults();
    testHosting();
    testPanel();
    testDrawingCost();
    testAutomation();
    testPresets();
    testTransport();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
