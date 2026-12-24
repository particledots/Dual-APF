#include "Parameters.h"
#include <dualapf/Params.h>

namespace DaParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, std::function<juce::String (float, int)> text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
}

juce::String phaseText (float v)
{
    char buf[32];
    da::formatHz (da::phaseHz (v), buf, (int) sizeof (buf));
    return buf;
}

juce::String glideText (float v)
{
    const float s = da::glideSeconds (v);
    if (s <= 0.0f) return "off";
    return s < 0.9995f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String signedPercentText (float v) { const int p = juce::roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + juce::String (p) + "%"; }

juce::String levelText (float v)
{
    const float db = da::levelDb (v);
    if (db <= -119.0f) return "off";
    if (std::fabs (db) < 0.05f) return "0.0 dB";
    return (db > 0.0f ? "+" : "") + (std::fabs (db) < 9.95f ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
}

juce::String lfoRateText (float v, bool sync)
{
    if (sync) return da::kDivisionNames[da::divisionIndex (v)];
    const float hz = da::lfoHz (v);
    return juce::String (hz, hz < 0.995f ? 2 : 1) + " Hz";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const da::Params d;
    auto textOf = [] (juce::String (*fn) (float)) { return [fn] (float v, int) { return fn (v); }; };
    auto rate = [] (float v, int) { return lfoRateText (v, false); };
    const juce::StringArray cv { "Off", "LFO 1", "LFO 2", "Side chain" };
    const juce::StringArray shapes { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" };

    addChoice (l, routing, "Routing", { "Channel 1", "Parallel", "Series", "Mono to stereo", "Stereo" }, d.routing);
    addFloat (l, phase1, "Channel 1 Phase", 0.0f, 1.0f, d.phase[0], textOf (phaseText));
    addChoice (l, poles1, "Channel 1 Poles", { "1-pole", "2-pole" }, d.poles1);
    addChoice (l, cv1Source, "Channel 1 CV", cv, d.cvSource[0]);
    addFloat (l, cv1Amount, "Channel 1 CV Amount", -1.0f, 1.0f, d.cvAmount[0], textOf (signedPercentText));
    addFloat (l, phase2, "Channel 2 Phase", 0.0f, 1.0f, d.phase[1], textOf (phaseText));
    addChoice (l, cv2Source, "Channel 2 CV", cv, d.cvSource[1]);
    addFloat (l, cv2Amount, "Channel 2 CV Amount", -1.0f, 1.0f, d.cvAmount[1], textOf (signedPercentText));
    addFloat (l, keys, "Keys", 0.0f, 1.0f, d.keys, textOf (percentText));
    addFloat (l, glide, "Glide", 0.0f, 1.0f, d.glide, textOf (glideText));
    addFloat (l, lfo1Rate, "LFO 1 Rate", 0.0f, 1.0f, d.lfoRate[0], rate);
    addChoice (l, lfo1Shape, "LFO 1 Shape", shapes, d.lfoShape[0]);
    addBool (l, lfo1Sync, "LFO 1 Sync", d.lfoSync[0]);
    addFloat (l, lfo2Rate, "LFO 2 Rate", 0.0f, 1.0f, d.lfoRate[1], rate);
    addChoice (l, lfo2Shape, "LFO 2 Shape", shapes, d.lfoShape[1]);
    addBool (l, lfo2Sync, "LFO 2 Sync", d.lfoSync[1]);
    addFloat (l, mix, "Mix", 0.0f, 1.0f, d.mix, textOf (percentText));
    addFloat (l, level, "Level", 0.0f, 1.0f, d.level, textOf (levelText));
    return l;
}
}
