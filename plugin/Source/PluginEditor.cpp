#include "PluginEditor.h"
#include <complex>

using namespace DaStyle;
using Kind = DaSegments::Kind;

namespace
{
    juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& smallCaps() { static const juce::Font f = font (9.5f, false, 1.3f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.5f, true, 1.4f); return f; }

    // ---- layout (panel units, from the approved draft 1)
    constexpr float kFaderX[2] = { 56.0f, 762.0f };              // the Phase faders
    constexpr float kFaderTop = 100.0f, kFaderBottom = 312.0f;
    constexpr float kChX[2] = { 14.0f, 720.0f };                 // the channels' frames
    constexpr float kChRight = 112.0f;                           // from a channel's left edge to its Poles and CV column
    constexpr float kRouteX = 284.0f, kRouteY = 142.0f;          // the routing's drawing: its input, its centre line
    constexpr float kOutX = kRouteX + 392.0f, kMixX = kRouteX + 320.0f;
    constexpr float kGX0 = 300.0f, kGX1 = 690.0f;                // the two graphs
    constexpr float kPY0 = 190.0f, kPY1 = 264.0f, kLY0 = 274.0f, kLY1 = 362.0f;
    constexpr float kRow2 = 418.5f, kRow2H = 146.0f;
    constexpr float kLfoX[2] = { 190.5f, 386.5f }, kLfoOutX[2] = { 266.0f, 462.0f }, kLfoLamp[2] = { 356.0f, 552.0f };
    constexpr float kCvInX[2] = { 175.0f, 881.0f }, kCvY[2] = { 399.0f, 409.0f };   // the lines from the LFOs to the channels
    constexpr float kRow1Bottom = 390.5f;
    constexpr float kOutLampX[2] = { 846.0f, 866.0f }, kOutLampY = 535.0f;
    constexpr float kDbTop = 6.0f, kDbBottom = -42.0f;

    float graphX (double hz) { return kGX0 + (kGX1 - kGX0) * (float) (std::log (hz / 16.0) / std::log (20000.0 / 16.0)); }
    float phaseY (double degrees) { return kPY0 + 4.0f + (kPY1 - kPY0 - 8.0f) * (float) (-degrees / 360.0); }
    float levelY (double db) { return kLY0 + 8.0f + (kLY1 - kLY0 - 14.0f) * (float) ((kDbTop - juce::jlimit ((double) kDbBottom, (double) kDbTop, db)) / (kDbTop - kDbBottom)); }
    float faderY (double hz) { return kFaderBottom - (kFaderBottom - kFaderTop) * (float) juce::jlimit (0.0, 1.0, std::log (hz / 16.0) / std::log (1000.0)); }

    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
    void line (juce::Graphics& g, float x0, float y0, float x1, float y1)
    {
        juce::Path p;
        p.startNewSubPath (x0, y0);
        p.lineTo (x1, y1);
        stroke (g, p);
    }
    void dashedPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float on = 1.5f, float off = 3.0f)
    {
        juce::Path d;
        const float dash[2] = { on, off };
        juce::PathStrokeType (0.9f).createDashedStroke (d, p, dash, 2);
        g.setColour (c);
        g.fillPath (d);
    }
    // A horizontal line from x0 to x1 that hops over the vertical lines at 'hops' (each hop a small arch).
    void hLine (juce::Path& p, float y, float x0, float x1, std::initializer_list<float> hops, bool start = true)
    {
        std::vector<float> h;
        for (float x : hops) if (x > std::min (x0, x1) + 6.0f && x < std::max (x0, x1) - 6.0f) h.push_back (x);
        const float dir = x1 > x0 ? 1.0f : -1.0f;
        std::sort (h.begin(), h.end(), [dir] (float a, float b) { return dir > 0 ? a < b : a > b; });
        if (start) p.startNewSubPath (x0, y); else p.lineTo (x0, y);
        for (float x : h)
        {
            p.lineTo (x - 5.0f * dir, y);
            p.quadraticTo (x, y - 9.0f, x + 5.0f * dir, y);
        }
        p.lineTo (x1, y);
    }
    void arrowUp (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x - 3.2f, y + 6.0f, x + 3.2f, y + 6.0f);
        g.setColour (gold());
        g.fillPath (a);
    }
    void arrowDown (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x - 3.2f, y - 6.0f, x + 3.2f, y - 6.0f);
        g.setColour (gold());
        g.fillPath (a);
    }
    void arrowRight (juce::Graphics& g, float x, float y)
    {
        juce::Path a;
        a.addTriangle (x, y, x - 6.0f, y - 3.2f, x - 6.0f, y + 3.2f);
        g.setColour (gold());
        g.fillPath (a);
    }
    // A lamp whose brightness follows a level: a thin ring when silent.
    void levelLamp (juce::Graphics& g, float x, float y, float level, float r = 2.6f)
    {
        const float d = 20.0f * std::log10 (std::max (1.0e-6f, level));
        if (d < -54.0f) { drawLamp (g, x, y, false, r); return; }
        const float a = juce::jlimit (0.2f, 1.0f, (d + 54.0f) / 54.0f);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.35f + 0.65f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }
    void node (juce::Graphics& g, float x, float y, const juce::String& t, float r = 8.0f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, r * 2.0f, r * 2.0f, 0.8f);
        textAt (g, t, x, y + 3.8f, text(), t == "+" ? 11.0f : 10.0f);
    }
    void filterBox (juce::Graphics& g, float x, float y, const juce::String& t)
    {
        const juce::Rectangle<float> r (x - 15.0f, y - 10.0f, 30.0f, 20.0f);
        g.setColour (panel());
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (r, 5.0f, 0.9f);
        textAt (g, t, x, y + 4.0f, text(), 11.0f);
        arrowRight (g, x - 15.0f, y);
    }
    void poly (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts)
    {
        juce::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        stroke (g, p);
    }
    void dot (juce::Graphics& g, float x, float y) { g.setColour (gold()); g.fillEllipse (x - 1.9f, y - 1.9f, 3.8f, 3.8f); }

    // a frame with its title set into the top line
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title, bool centred)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont());
        const float tx = centred ? x + w * 0.5f - tw * 0.5f : x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), juce::Justification::centredLeft);
    }
    void note (juce::Graphics& g, const juce::String& s, float x, float y, juce::Justification j = juce::Justification::centredLeft,
               juce::Colour c = muted())
    {
        textAt (g, s, x, y, c, 8.5f, j, false, 0.8f);
    }

    void modLamp (juce::Graphics& g, float x, float y, float amount, bool used, float r = 2.8f)
    {
        if (! used || amount < 0.02f)
        {
            g.setColour (muted().withMultipliedAlpha (used ? 1.0f : dimAlpha));
            g.drawEllipse (x - r + 0.3f, y - r + 0.3f, 2.0f * r - 0.6f, 2.0f * r - 0.6f, 0.9f);
            return;
        }
        const float a = juce::jlimit (0.0f, 1.0f, amount);
        g.setColour (lamp().withAlpha (0.22f * a));
        g.fillEllipse (x - r * 2.2f, y - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setColour (lamp().withAlpha (0.3f + 0.7f * a));
        g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
    }

    // What is heard, and what moves it (the dimming rules, the flow lines, the lamps).
    bool channelHeard (int ch, const da::Params& s) { return ch == 0 || s.routing != da::RouteCh1; }
    bool lfoMoves (int lfo, int ch, const da::Params& s) { return channelHeard (ch, s) && s.cvSource[ch] == da::CvLfo1 + lfo; }
    bool lfoUsed (int lfo, const da::Params& s) { return lfoMoves (lfo, 0, s) || lfoMoves (lfo, 1, s); }

    // A control that does nothing at the moment is dimmed (and its arc and label with it).
    bool isDimmed (const juce::String& id, const da::Params& s)
    {
        using namespace DaParams;
        if (id == cv1Amount) return s.cvSource[0] == da::CvOff;
        if (id == phase2 || id == cv2Source) return ! channelHeard (1, s);
        if (id == cv2Amount) return ! channelHeard (1, s) || s.cvSource[1] == da::CvOff;
        if (id == glide) return s.keys <= 0.0f;
        if (id == lfo1Rate || id == lfo1Shape || id == lfo1Sync) return ! lfoUsed (0, s);
        if (id == lfo2Rate || id == lfo2Shape || id == lfo2Sync) return ! lfoUsed (1, s);
        return false;
    }

    // Draws something dimmed when 'dimmed' is true.
    template <typename Fn> void maybeDim (juce::Graphics& g, bool dimmed, Fn&& draw)
    {
        if (dimmed) g.beginTransparencyLayer (dimAlpha);
        draw();
        if (dimmed) g.endTransparencyLayer();
    }
}

// ================================================================================================ the controls

const std::vector<DualApfPanel::KnobInfo>& DualApfPanel::knobInfo()
{
    using namespace DaParams;
    static const std::vector<KnobInfo> k = {
        { cv1Amount, kChX[0] + kChRight + 49.0f, 258.0f, 29.0f, "AMOUNT", true,  70.0f },
        { cv2Amount, kChX[1] + kChRight + 49.0f, 258.0f, 29.0f, "AMOUNT", true,  70.0f },
        { keys,       56.0f, 468.0f, 18.0f, "KEYS",  false, 60.0f },
        { glide,     134.0f, 468.0f, 18.0f, "GLIDE", false, 60.0f },
        { lfo1Rate,  236.0f, 474.0f, 22.0f, "RATE",  false, 76.0f },
        { lfo2Rate,  432.0f, 474.0f, 22.0f, "RATE",  false, 76.0f },
        { mix,       820.0f, 468.0f, 18.0f, "MIX",   false, 60.0f },
        { level,     892.0f, 468.0f, 18.0f, "LEVEL", false, 60.0f },
    };
    return k;
}

DualApfPanel::DualApfPanel (DualApfAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace DaParams;

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    {
        juce::StringArray zooms;
        for (float z : DualApfAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<DaMenu> ("", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (872, 17, 68, 18);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo()) knob (k);

    // Channels
    for (int ch = 0; ch < 2; ++ch)
    {
        faders[ch] = std::make_unique<DaFader> (proc.getValueTreeState(), ch == 0 ? phase1 : phase2);
        faders[ch]->setBounds ((int) kFaderX[ch] - 12, (int) kFaderTop - 6, 24, (int) (kFaderBottom - kFaderTop) + 12);
        addAndMakeVisible (*faders[ch]);
        const int x = (int) (kChX[ch] + kChRight);
        menuFor (ch == 0 ? cv1Source : cv2Source, "", { "OFF", "LFO 1", "LFO 2", "SIDE CHAIN" }, { x, 183, 98, 18 });
    }
    segs (poles1, { u8 ("1-POLE \xc2\xb7 180\xc2\xb0"), u8 ("2-POLE \xc2\xb7 360\xc2\xb0") }, { (int) (kChX[0] + kChRight) - 4, 103, 104, 36 }, Kind::Rows);

    // Routing
    menuFor (routing, "", { "CHANNEL 1", "PARALLEL", "SERIES", "MONO TO STEREO", "STEREO" }, { 270, 78, 140, 18 });

    // LFOs
    const juce::StringArray shapes { "SINE", "TRI", "SAW UP", "SAW DN", "SQUARE", "RND ST", "RND SM" };
    for (int k = 0; k < 2; ++k)
    {
        const int x = (int) kLfoX[k] + 92;
        menuFor (k == 0 ? lfo1Shape : lfo2Shape, "", shapes, { x, 455, 82, 18 });
        segs (k == 0 ? lfo1Sync : lfo2Sync, { "SYNC" }, { x - 4, 483, (int) DaSegments::naturalWidth ("SYNC") + 2, 18 }, Kind::Option);
    }

    // Presets (Logic's preset menu has the same list)
    {
        juce::StringArray shortNames;
        for (const auto& info : da::presets::kInfo) shortNames.add (info.shortName);
        menus.push_back (std::make_unique<DaMenu> ("", shortNames));
        presetMenu = menus.back().get();
        for (int i = 0; i < da::presets::kNumPresets; ++i) presetMenu->addItem (da::presets::kInfo[i].name, i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (596, 440, 152, 18);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i >= 0) proc.setCurrentProgram (i);
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

DualApfPanel::~DualApfPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DualApfPanel::dim (juce::Component* c, bool dimmed)
{
    if (c == nullptr || c->isEnabled() == ! dimmed) return;
    c->setEnabled (! dimmed);                 // drawn dimmed by the control itself (see Controls.h)
}

DaKnob& DualApfPanel::knob (const KnobInfo& k)
{
    knobs.push_back (std::make_unique<DaKnob> (proc.getValueTreeState(), k.id));
    auto& s = *knobs.back();
    const int d = juce::roundToInt (k.r * 2.0f);
    s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
    s.setComponentID (k.id);
    addAndMakeVisible (s);
    return s;
}

DaSegments& DualApfPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<DaSegments> (*prm, std::move (labels), kind));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

DaMenu& DualApfPanel::menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r)
{
    menus.push_back (std::make_unique<DaMenu> (prefix, std::move (shortNames)));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<DaMenu*> DualApfPanel::getMenus()
{
    std::vector<DaMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

juce::Array<juce::Rectangle<int>> DualApfPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ (int) kGX0 - 1, (int) kPY0 - 1, (int) (kGX1 - kGX0) + 2, (int) (kLY1 - kPY0) + 2 });      // the graphs
    for (int ch = 0; ch < 2; ++ch)
    {
        a.add ({ (int) kFaderX[ch] - 22, (int) kFaderTop - 5, 8, (int) (kFaderBottom - kFaderTop) + 10 });   // the marks
        a.add ({ (int) kLfoLamp[ch] - 8, (int) kRow2 + 10, 16, 16 });
    }
    a.add ({ (int) kRouteX - 8, (int) kRouteY - 24, 16, 50 });                                         // the routing's lamps
    a.add ({ (int) kOutX - 8, (int) kRouteY - 24, 16, 50 });
    a.add ({ (int) kOutLampX[0] - 8, (int) kOutLampY - 8, 36, 16 });                                   // the output lights
    return a;
}

// Where a knob's value is drawn (redrawn only when it changes, or its knob is dimmed).
juce::Rectangle<int> DualApfPanel::valueArea (const KnobInfo& k)
{
    const float y = k.r > 20.0f ? k.y + k.r + 33.0f : k.y + k.r + 27.0f;
    return juce::Rectangle<float> (k.x - k.room * 0.5f - 3.0f, y - 11.0f, k.room + 6.0f, 15.0f).getSmallestIntegerContainer();
}
juce::Rectangle<int> DualApfPanel::faderValueArea (int ch)
{
    return juce::Rectangle<float> (kFaderX[ch] + 8.0f - 36.0f, 353.0f, 72.0f, 15.0f).getSmallestIntegerContainer();
}
juce::Rectangle<int> DualApfPanel::presetArea() { return { 590, 470, 168, 48 }; }

juce::String DualApfPanel::valueText (const char* idc) const
{
    using namespace DaParams;
    const juce::String id (idc);
    const auto& s = shown;
    if (id == cv1Amount) return signedPercentText (s.cvAmount[0]);
    if (id == cv2Amount) return signedPercentText (s.cvAmount[1]);
    if (id == keys) return percentText (s.keys);
    if (id == glide) return glideText (s.glide);
    if (id == lfo1Rate) return lfoRateText (s.lfoRate[0], s.lfoSync[0]);
    if (id == lfo2Rate) return lfoRateText (s.lfoRate[1], s.lfoSync[1]);
    if (id == mix) return percentText (s.mix);
    if (id == level) return levelText (s.level);
    return {};
}

// What the fixed artwork depends on: the routing, the poles, and what moves what (which also decides the dimming).
int DualApfPanel::backdropKey() const
{
    return shown.routing + 8 * (shown.poles1 + 2 * (shown.cvSource[0] + 4 * (shown.cvSource[1] + 4 * (shown.keys <= 0.0f ? 1 : 0))));
}

void DualApfPanel::timerCallback()
{
    shown = proc.readParams();
    const auto& eng = proc.getEngine();
    for (int s = 0; s < 2; ++s)
    {
        meterIn[s] = std::max (eng.inPeak (s), meterIn[s] * 0.85f);
        meterOut[s] = std::max (eng.outPeak (s), meterOut[s] * 0.85f);
    }

    const int key = backdropKey();
    if (key != shownKey)
    {
        shownKey = key;
        backdrop.repaint();
    }

    // Controls that do nothing at the moment are dimmed.
    for (auto* c : getChildren())
        if (c != &backdrop) dim (c, isDimmed (c->getComponentID(), shown));

    // the preset chosen (also from Logic's own preset menu)
    if (presetMenu != nullptr && presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    // Values and the preset's lines change only when a control does: redrawn then, not 30 times a second.
    const auto& info = knobInfo();
    if (shownValues.size() != (int) info.size()) { shownValues.clearQuick(); for (size_t i = 0; i < info.size(); ++i) shownValues.add ({}); }
    for (size_t i = 0; i < info.size(); ++i)
    {
        const juce::String t = valueText (info[i].id) + (isDimmed (info[i].id, shown) ? "|dim" : "");
        if (t != shownValues[(int) i]) { shownValues.set ((int) i, t); repaint (valueArea (info[i])); }
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        const juce::String t = DaParams::phaseText (shown.phase[ch]) + (channelHeard (ch, shown) ? "" : "|dim");
        if (t != shownFader[ch]) { shownFader[ch] = t; repaint (faderValueArea (ch)); }
    }
    if (proc.getCurrentProgram() != shownPreset) { shownPreset = proc.getCurrentProgram(); repaint (presetArea()); }

    for (const auto& r : liveAreas()) repaint (r);
}

juce::Component* DualApfPanel::findChildById (const char* id) const
{
    for (auto* ch : getChildren()) if (ch->getComponentID() == id) return ch;
    return nullptr;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void DualApfPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "DUAL-APF", titleFont(), 480.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (240.0f, 24.6f, ornamentLeftEnd - 240.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 720.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (238.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (718.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);
    note (g, "ZOOM", 864.0f, 30.0f, juce::Justification::centredRight);

    // Section frames, each with its title set into the top line
    const bool two = channelHeard (1, shown);
    frame (g, 14.5f, 60.5f, 226, 330, "CHANNEL 1", false);
    frame (g, 252.5f, 60.5f, 456, 330, u8 ("ROUTING  \xc2\xb7  LIVE"), true);
    maybeDim (g, ! two, [&] { frame (g, 720.5f, 60.5f, 226, 330, "CHANNEL 2", false); });
    frame (g, 14.5f, kRow2, 164, kRow2H, "KEYS", false);
    for (int k = 0; k < 2; ++k)
        maybeDim (g, ! lfoUsed (k, shown), [&]
        {
            frame (g, kLfoX[k], kRow2, 184, kRow2H, k == 0 ? "LFO 1" : "LFO 2", false);
            textIn (g, "SHAPE", rowFont(), kLfoX[k] + 92.0f, 449.0f, goldText(), juce::Justification::centredLeft);
        });
    frame (g, 582.5f, kRow2, 180, kRow2H, "PRESETS", false);
    frame (g, 774.5f, kRow2, 172, kRow2H, "OUTPUT", false);

    // Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the bipolar ones), and their labels;
    // dimmed with their knob
    for (const auto& k : knobInfo())
        maybeDim (g, isDimmed (k.id, shown), [&]
        {
            juce::Path arc;
            arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
            g.setColour (gold());
            g.strokePath (arc, juce::PathStrokeType (0.9f));
            const float d = k.r * 0.70710678f;
            g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
            g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
            if (k.bipolar)
            {
                g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
                textAt (g, u8 ("\xe2\x88\x92"), k.x - k.r - 1.0f, k.y + 31.0f, muted(), 11.0f);
                textAt (g, "+", k.x + k.r + 1.0f, k.y + 31.0f, muted(), 11.0f);
            }
            if (k.r > 20.0f) textIn (g, k.label, capsFont(), k.x, k.y + k.r + 19.0f, text(), juce::Justification::centred);
            else             textIn (g, k.label, smallCaps(), k.x, k.y + k.r + 14.0f, text(), juce::Justification::centred);
        });

    // ---- the channels: the fader's slot, its scale (Hz) and its two ends in degrees, the Poles and CV labels
    for (int ch = 0; ch < 2; ++ch)
        maybeDim (g, ! channelHeard (ch, shown), [&]
        {
            const float x = kFaderX[ch], rx = kChX[ch] + kChRight;
            g.setColour (skirt());
            g.fillRoundedRectangle (x - 3.0f, kFaderTop, 6.0f, kFaderBottom - kFaderTop, 3.0f);
            g.setColour (gold());
            g.drawRoundedRectangle (x - 3.0f, kFaderTop, 6.0f, kFaderBottom - kFaderTop, 3.0f, 0.8f);
            struct Mark { double hz; const char* t; };
            for (const Mark m : { Mark { 16, "16" }, Mark { 50, "50" }, Mark { 160, "160" }, Mark { 506, "500" }, Mark { 1600, "1.6k" }, Mark { 5000, "5k" }, Mark { 16000, "16k" } })
            {
                g.setColour (gold());
                g.fillRect (x + 12.0f, faderY (m.hz) - 0.4f, 6.0f, 0.8f);
                textAt (g, m.t, x + 23.0f, faderY (m.hz) + 3.5f, muted(), 9.5f, juce::Justification::centredLeft);
            }
            const bool one = ch == 0 && shown.poles1 == da::OnePole;
            textAt (g, u8 (one ? "180\xc2\xb0" : "360\xc2\xb0"), x, kFaderTop - 8.0f, goldText(), 9.5f);
            textAt (g, u8 ("0\xc2\xb0"), x, kFaderBottom + 14.0f, goldText(), 9.5f);
            textIn (g, "PHASE", capsFont(), x + 8.0f, 349.0f, text(), juce::Justification::centred);
            textIn (g, "POLES", rowFont(), rx, 96.0f, goldText(), juce::Justification::centredLeft);
            textIn (g, "CV", rowFont(), rx, 176.0f, goldText(), juce::Justification::centredLeft);
            if (ch == 1)
            {
                drawLamp (g, rx + 4.0f, 112.0f, true);
                textIn (g, u8 ("2-POLE \xc2\xb7 360\xc2\xb0"), font (10.5f, false, 0.6f), rx + 13.0f, 116.0f, text(), juce::Justification::centredLeft);
                note (g, "ALWAYS", rx + 13.0f, 131.0f);
            }
        });

    // ---- Routing · Live: the drawing, the graphs' boxes and grids
    note (g, "WHAT THE TWO FILTERS DO NOW", 690.0f, 90.0f, juce::Justification::centredRight);
    paintRouting (g);
    auto dashedAcross = [&] (float y)
    {
        juce::Path p;
        p.startNewSubPath (kGX0, y);
        p.lineTo (kGX1, y);
        dashedPath (g, p, faint(), 2.0f, 3.0f);
    };
    for (int gr = 0; gr < 2; ++gr)
    {
        const float y0 = gr == 0 ? kPY0 : kLY0, y1 = gr == 0 ? kPY1 : kLY1;
        g.setColour (faint());
        g.drawRoundedRectangle (kGX0, y0, kGX1 - kGX0, y1 - y0, 4.0f, 0.8f);
        g.setColour (faint().withAlpha (0.6f));
        for (double hz : { 100.0, 1000.0, 10000.0 }) g.fillRect (graphX (hz) - 0.3f, y0, 0.6f, y1 - y0);
    }
    dashedAcross (phaseY (-180.0));
    dashedAcross (levelY (0.0));
    dashedAcross (levelY (-20.0));
    auto tick = [&] (const char* t, float y) { textAt (g, u8 (t), kGX0 - 6.0f, y + 3.0f, muted(), 8.5f, juce::Justification::centredRight); };
    tick ("0\xc2\xb0", phaseY (0.0));
    tick ("\xe2\x88\x92" "180\xc2\xb0", phaseY (-180.0));
    tick ("\xe2\x88\x92" "360\xc2\xb0", phaseY (-360.0));
    tick ("0 dB", levelY (0.0));
    tick ("\xe2\x88\x92" "20", levelY (-20.0));
    tick ("\xe2\x88\x92" "40", levelY (-40.0));
    textAt (g, "100", graphX (100.0), 377.0f, muted(), 8.5f);
    textAt (g, "1k", graphX (1000.0), 377.0f, muted(), 8.5f);
    textAt (g, "10k", graphX (10000.0), 377.0f, muted(), 8.5f);

    paintFlowLines (g);

    // ---- Keys, Output
    note (g, "NOTES MOVE BOTH CHANNELS", 96.5f, 537.0f, juce::Justification::centred);
    note (g, "FROM MIDDLE C", 96.5f, 551.0f, juce::Justification::centred);
    note (g, "L", kOutLampX[0], 550.0f, juce::Justification::centred);
    note (g, "R", kOutLampX[1], 550.0f, juce::Justification::centred);
}

// The drawing of what the chosen routing does (the lamps at both ends are live).
void DualApfPanel::paintRouting (juce::Graphics& g)
{
    const float x = kRouteX, y = kRouteY;
    const auto centred = juce::Justification::centred;
    const bool apart = shown.routing == da::RouteMonoToStereo || shown.routing == da::RouteStereo;
    if (! apart)
    {
        const bool par = shown.routing == da::RouteParallel;
        const float dry = par ? y - 32.0f : y - 28.0f;
        note (g, "IN", x, y + 17.0f, centred);
        note (g, "OUT", kOutX, y + 17.0f, centred);
        poly (g, { { x + 40.0f, y }, { x + 40.0f, dry }, { kMixX, dry }, { kMixX, y - 8.0f } });
        dot (g, x + 40.0f, y);
        note (g, "DRY", x + 180.0f, dry - 4.0f, centred);
        if (par)
        {
            const float sum = x + 215.0f;
            line (g, x + 5.0f, y, x + 80.0f, y);
            for (float d : { -13.0f, 13.0f }) poly (g, { { x + 80.0f, y }, { x + 80.0f, y + d }, { sum, y + d }, { sum, y } });
            line (g, sum, y, kOutX - 5.0f, y);
            filterBox (g, x + 140.0f, y - 13.0f, "1");
            filterBox (g, x + 140.0f, y + 13.0f, "2");
            node (g, sum, y, u8 ("\xc2\xbd"));
            note (g, "THE SAME FOR LEFT AND RIGHT", x + 165.0f, y + 35.0f, centred);
        }
        else
        {
            line (g, x + 5.0f, y, kOutX - 5.0f, y);
            filterBox (g, x + 120.0f, y, "1");
            if (shown.routing == da::RouteSeries) filterBox (g, x + 215.0f, y, "2");
            note (g, "THE SAME FOR LEFT AND RIGHT", x + 168.0f, y + 26.0f, centred);
        }
        node (g, kMixX, y, "+");
        arrowRight (g, kMixX - 8.0f, y);
        arrowDown (g, kMixX, y - 8.0f);
        note (g, "MIX", kMixX, y + 20.0f, centred);
        return;
    }
    const bool mono = shown.routing == da::RouteMonoToStereo;
    for (int s = 0; s < 2; ++s)
    {
        const float yy = s == 0 ? y - 15.0f : y + 17.0f;
        const char* side = s == 0 ? "L" : "R";
        if (mono) poly (g, { { x + 70.0f, y + 1.0f }, { x + 70.0f, yy }, { kOutX - 5.0f, yy } });
        else
        {
            line (g, x + 5.0f, yy, kOutX - 5.0f, yy);
            note (g, side, x - 12.0f, yy + 3.0f, centred);
        }
        filterBox (g, x + 180.0f, yy, s == 0 ? "1" : "2");
        node (g, kMixX, yy, "+", 7.0f);
        arrowRight (g, kMixX - 7.0f, yy);
        note (g, side, kOutX + 12.0f, yy + 3.0f, centred);
    }
    if (mono)
    {
        line (g, x + 5.0f, y + 1.0f, x + 70.0f, y + 1.0f);
        note (g, "L + R", x + 2.0f, y + 18.0f, centred);
    }
    note (g, "MIX: EACH SIDE WITH ITS OWN DRY", x + 215.0f, y + 41.0f, centred);
}

// Lines from the LFOs to the channels they move: true connections only.
void DualApfPanel::paintFlowLines (juce::Graphics& g)
{
    int uses[2] = {};
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < 2; ++k)
            if (lfoMoves (k, ch, shown))
            {
                ++uses[k];
                // the lower line hops over the other LFO's line where that one goes up past it
                const bool hop = ch == 1 && k == 0 && lfoMoves (1, 0, shown);
                juce::Path p;
                p.startNewSubPath (kLfoOutX[k], kRow2);
                p.lineTo (kLfoOutX[k], kCvY[ch]);
                if (hop) hLine (p, kCvY[ch], kLfoOutX[k], kCvInX[ch], { kLfoOutX[1] }, false);
                p.lineTo (kCvInX[ch], kCvY[ch]);
                p.lineTo (kCvInX[ch], kRow1Bottom + 1.0f);
                stroke (g, p);
                arrowUp (g, kCvInX[ch], kRow1Bottom);
            }
    for (int k = 0; k < 2; ++k) if (uses[k] == 2) dot (g, kLfoOutX[k], kCvY[1]);
}

// ------------------------------------------------------------------------------------------------ live drawing

// The phase of each channel and the level of what is heard, worked out as the engine does it (before Level).
void DualApfPanel::paintGraphs (juce::Graphics& g)
{
    using Cx = std::complex<double>;
    const auto& eng = proc.getEngine();
    const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
    const double c[2] = { (double) eng.centreNow (0), (double) eng.centreNow (1) };
    const int st1 = shown.poles1 == da::OnePole ? 1 : 2;
    const bool two = channelHeard (1, shown);
    const bool apart = shown.routing == da::RouteMonoToStereo || shown.routing == da::RouteStereo;
    const double m = shown.mix;
    juce::Path ph[2], lv[2];
    const int n = 260;
    for (int i = 0; i < n; ++i)
    {
        const double f = std::min (16.0 * std::pow (20000.0 / 16.0, (double) i / (n - 1)), 0.49 * sr);
        const double d1 = st1 * da::stagePhase (f, c[0], sr), d2 = 2.0 * da::stagePhase (f, c[1], sr);
        const Cx h1 = std::polar (1.0, d1 * juce::MathConstants<double>::pi / 180.0), h2 = std::polar (1.0, d2 * juce::MathConstants<double>::pi / 180.0);
        Cx wet[2] = { h1, h2 };
        if (shown.routing == da::RouteParallel) wet[0] = 0.5 * (h1 + h2);
        if (shown.routing == da::RouteSeries) wet[0] = h1 * h2;
        const float x = graphX (f);
        const float yp[2] = { phaseY (d1), phaseY (d2) };
        for (int k = 0; k < 2; ++k)
        {
            const float yl = levelY (20.0 * std::log10 (std::max (1.0e-6, std::abs ((1.0 - m) + m * wet[k]))));
            if (i == 0) { ph[k].startNewSubPath (x, yp[k]); lv[k].startNewSubPath (x, yl); }
            else { ph[k].lineTo (x, yp[k]); lv[k].lineTo (x, yl); }
        }
    }
    const auto second = text().withAlpha (0.5f);
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> ((int) kGX0 + 1, (int) kPY0 + 1, (int) (kGX1 - kGX0) - 2, (int) (kLY1 - kPY0) - 2));
    if (two) { g.setColour (second); g.strokePath (ph[1], juce::PathStrokeType (1.2f)); }
    g.setColour (text());
    g.strokePath (ph[0], juce::PathStrokeType (1.5f));
    if (apart) { g.setColour (second); g.strokePath (lv[1], juce::PathStrokeType (1.2f)); }
    g.setColour (text());
    g.strokePath (lv[0], juce::PathStrokeType (1.5f));
    g.restoreState();

    // names, and each curve's number where it is half way
    textIn (g, "PHASE", smallCaps(), kGX1 - 8.0f, kPY0 + 13.0f, goldText(), juce::Justification::centredRight);
    textIn (g, "LEVEL YOU HEAR", smallCaps(), kGX0 + 8.0f, kLY0 + 13.0f, goldText(), juce::Justification::centredLeft);
    if (apart) note (g, "L BRIGHT, R FAINT", kGX1 - 8.0f, kLY0 + 13.0f, juce::Justification::centredRight);
    const float half1 = phaseY (-90.0 * st1), x1 = graphX (juce::jlimit (20.0, 12000.0, c[0])), x2 = graphX (juce::jlimit (20.0, 12000.0, c[1]));
    const bool oneLeft = x1 <= x2;
    auto number = [&] (const char* t, float x, float y, bool left, juce::Colour col)
    {
        textAt (g, t, juce::jlimit (kGX0 + 8.0f, kGX1 - 56.0f, x + (left ? -9.0f : 9.0f)), y + (left ? 13.0f : -7.0f), col, 10.0f);
    };
    number ("1", x1, half1, oneLeft, text());
    if (two) number ("2", x2, phaseY (-180.0), ! oneLeft, muted());
}

void DualApfPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();
    paintGraphs (g);

    // Values under the knobs and the faders, dimmed with them
    for (const auto& k : knobInfo())
    {
        const auto col = muted().withMultipliedAlpha (isDimmed (k.id, shown) ? dimAlpha : 1.0f);
        if (k.r > 20.0f) textAt (g, valueText (k.id), k.x, k.y + k.r + 33.0f, col, 10.0f, juce::Justification::centred, false, 0.6f);
        else             textAt (g, valueText (k.id), k.x, k.y + k.r + 27.0f, col, 9.5f, juce::Justification::centred, false, 0.4f);
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        const bool heard = channelHeard (ch, shown);
        textAt (g, DaParams::phaseText (shown.phase[ch]), kFaderX[ch] + 8.0f, 364.0f, muted().withMultipliedAlpha (heard ? 1.0f : dimAlpha), 10.0f,
                juce::Justification::centred, false, 0.6f);
        if (heard)                                               // where notes and CV have moved the fader to
        {
            const float x = kFaderX[ch] - 15.0f, y = faderY ((double) eng.centreNow (ch));
            juce::Path t;
            t.addTriangle (x, y, x - 6.0f, y - 3.5f, x - 6.0f, y + 3.5f);
            g.setColour (lamp());
            g.fillPath (t);
        }
    }

    // the routing's lamps, the LFOs' lamps, the output lights
    if (shown.routing == da::RouteStereo)
        for (int s = 0; s < 2; ++s) levelLamp (g, kRouteX, s == 0 ? kRouteY - 15.0f : kRouteY + 17.0f, meterIn[s], 2.8f);
    else levelLamp (g, kRouteX, shown.routing == da::RouteMonoToStereo ? kRouteY + 1.0f : kRouteY, std::max (meterIn[0], meterIn[1]), 2.8f);
    if (shown.routing == da::RouteStereo || shown.routing == da::RouteMonoToStereo)
        for (int s = 0; s < 2; ++s) levelLamp (g, kOutX, s == 0 ? kRouteY - 15.0f : kRouteY + 17.0f, meterOut[s], 2.8f);
    else levelLamp (g, kOutX, kRouteY, std::max (meterOut[0], meterOut[1]), 2.8f);
    for (int k = 0; k < 2; ++k) modLamp (g, kLfoLamp[k], kRow2 + 18.0f, 0.5f + 0.5f * eng.lfoNow (k), lfoUsed (k, shown));
    for (int s = 0; s < 2; ++s) levelLamp (g, kOutLampX[s], kOutLampY, meterOut[s], 3.0f);

    // Presets: lines about the one chosen
    const auto& info = da::presets::kInfo[juce::jlimit (0, da::presets::kNumPresets - 1, proc.getCurrentProgram())];
    float y = 482.0f;
    for (const char* t : { info.line1, info.line2, info.line3 })
    {
        textAt (g, u8 (t), 597.0f, y, muted(), 9.5f, juce::Justification::centredLeft);
        y += 14.0f;
    }
}

// ================================================================================================ editor

DualApfAudioProcessorEditor::DualApfAudioProcessorEditor (DualApfAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void DualApfAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = DualApfAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void DualApfAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void DualApfAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
