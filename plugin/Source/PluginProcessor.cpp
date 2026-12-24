#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // The order of the fast-access table (the same as the control list).
    enum Slot
    {
        sRouting, sPhase1, sPoles1, sCv1Src, sCv1Amt, sPhase2, sCv2Src, sCv2Amt, sKeys, sGlide,
        sLfo1Rate, sLfo1Shape, sLfo1Sync, sLfo2Rate, sLfo2Shape, sLfo2Sync, sMix, sLevel,
        kSlots
    };
    static_assert (kSlots == DaParams::kNumControls, "every control has a slot");
}

DualApfAudioProcessor::DualApfAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", DaParams::createLayout())
{
    int i = 0;
    for (auto* base : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (i < DaParams::kNumControls) { prm[i] = rp; p[i++] = apvts.getRawParameterValue (rp->paramID); }
    jassert (i == DaParams::kNumControls);
    // So the panel shows the right values even before Logic starts the audio (Logic prepares it again anyway).
    engine.setParams (readParams());
    engine.prepare (48000.0);
}

da::Params DualApfAudioProcessor::readParams() const
{
    auto v = [this] (int s) { return p[s]->load (std::memory_order_relaxed); };
    auto n = [this] (int s) { return juce::roundToInt (p[s]->load (std::memory_order_relaxed)); };
    auto b = [this] (int s) { return p[s]->load (std::memory_order_relaxed) > 0.5f; };
    da::Params P;
    P.routing = n (sRouting); P.poles1 = n (sPoles1);
    P.phase[0] = v (sPhase1); P.cvSource[0] = n (sCv1Src); P.cvAmount[0] = v (sCv1Amt);
    P.phase[1] = v (sPhase2); P.cvSource[1] = n (sCv2Src); P.cvAmount[1] = v (sCv2Amt);
    P.keys = v (sKeys); P.glide = v (sGlide);
    P.lfoRate[0] = v (sLfo1Rate); P.lfoShape[0] = n (sLfo1Shape); P.lfoSync[0] = b (sLfo1Sync);
    P.lfoRate[1] = v (sLfo2Rate); P.lfoShape[1] = n (sLfo2Shape); P.lfoSync[1] = b (sLfo2Sync);
    P.mix = v (sMix); P.level = v (sLevel);
    return P;
}

void DualApfAudioProcessor::writeParams (const da::Params& P)
{
    auto set = [this] (int s, float real)
    {
        auto* r = prm[s];
        const float v = r->convertTo0to1 (real);
        if (std::fabs (r->getValue() - v) > 1.0e-7f) r->setValueNotifyingHost (v);
    };
    auto f = [] (bool b) { return b ? 1.0f : 0.0f; };
    set (sRouting, (float) P.routing); set (sPoles1, (float) P.poles1);
    set (sPhase1, P.phase[0]); set (sCv1Src, (float) P.cvSource[0]); set (sCv1Amt, P.cvAmount[0]);
    set (sPhase2, P.phase[1]); set (sCv2Src, (float) P.cvSource[1]); set (sCv2Amt, P.cvAmount[1]);
    set (sKeys, P.keys); set (sGlide, P.glide);
    set (sLfo1Rate, P.lfoRate[0]); set (sLfo1Shape, (float) P.lfoShape[0]); set (sLfo1Sync, f (P.lfoSync[0]));
    set (sLfo2Rate, P.lfoRate[1]); set (sLfo2Shape, (float) P.lfoShape[1]); set (sLfo2Sync, f (P.lfoSync[1]));
    set (sMix, P.mix); set (sLevel, P.level);
}

void DualApfAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, da::presets::kNumPresets - 1, index);
    writeParams (da::presets::presetParams (index));
    currentPreset = index;
}

void DualApfAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate);
    setLatencySamples (0);
    const size_t n = (size_t) juce::jmax (samplesPerBlock, 16384);
    for (auto* v : { &inL, &inR, &scL, &scR, &outL, &outR }) v->assign (n, 0.0f);
}

bool DualApfAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    auto okInput = [] (const juce::AudioChannelSet& s, bool mayBeOff)
    {
        return (mayBeOff && s.isDisabled()) || s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo();
    };
    return layouts.inputBuses.size() == 2
        && okInput (layouts.getChannelSet (true, 0), false)
        && okInput (layouts.getChannelSet (true, 1), true);
}

void DualApfAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                                engine.noteOn (m.getNoteNumber());
    else if (m.isNoteOff())                          engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void DualApfAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());
    {
        // Logic's tempo and bar, for the synced LFOs
        double bpm = 120.0, ppq = -1.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (const auto q = pos->getPpqPosition()) ppq = *q;
            }
        engine.setTransport (bpm, playing, ppq);
    }

    const int n = buffer.getNumSamples();
    auto out = getBusBuffer (buffer, false, 0);
    const int numOut = out.getNumChannels();
    if (numOut == 0 || n > (int) outL.size()) { midi.clear(); return; }

    // The inputs and the output share memory, so the inputs are copied out first.
    auto copyIn = [n] (const juce::AudioBuffer<float>& in, std::vector<float>& l, std::vector<float>& r, bool& stereo) -> bool
    {
        if (in.getNumChannels() == 0) return false;
        juce::FloatVectorOperations::copy (l.data(), in.getReadPointer (0), n);
        stereo = in.getNumChannels() > 1;
        if (stereo) juce::FloatVectorOperations::copy (r.data(), in.getReadPointer (1), n);
        return true;
    };
    bool inStereo = false, scStereo = false;
    const bool haveIn = copyIn (getBusBuffer (buffer, true, 0), inL, inR, inStereo);
    bool haveSc = false;
    if (auto* sc = getBus (true, 1); sc != nullptr && sc->isEnabled())
        haveSc = copyIn (getBusBuffer (buffer, true, 1), scL, scR, scStereo);

    // Render up to each MIDI event, then apply it, so key tracking lands exactly where the note is in the bar.
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= pos) return;
        engine.process (haveIn ? inL.data() + pos : nullptr, haveIn && inStereo ? inR.data() + pos : nullptr,
                        haveSc ? scL.data() + pos : nullptr, haveSc && scStereo ? scR.data() + pos : nullptr,
                        outL.data() + pos, outR.data() + pos, end - pos);
        pos = end;
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderTo (n);

    if (numOut == 1)
        for (int i = 0; i < n; ++i) out.getWritePointer (0)[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
    else
    {
        juce::FloatVectorOperations::copy (out.getWritePointer (0), outL.data(), n);
        juce::FloatVectorOperations::copy (out.getWritePointer (1), outR.data(), n);
        for (int c = 2; c < numOut; ++c) out.clear (c, 0, n);
    }
    midi.clear();
}

juce::AudioProcessorEditor* DualApfAudioProcessor::createEditor()
{
    return new DualApfAudioProcessorEditor (*this);
}

void DualApfAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);   // the Preset menu's entry (0 = Init)
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void DualApfAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            currentPreset = tree.hasProperty ("preset") ? juce::jlimit (0, da::presets::kNumPresets - 1, (int) tree["preset"]) : 0;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DualApfAudioProcessor();
}
