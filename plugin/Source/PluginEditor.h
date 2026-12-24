// The DUAL-APF panel. Laid out at 960 x 578 units like the approved draft 1 (2026-12-24, the gold "sections" look of
// Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in Resona 0-47):
//   - the fixed artwork (frames, titles, labels, knob arcs, the faders' slots, the routing's drawing, the flow lines) is a
//     child component drawn once into a stored picture; it is drawn again only when the window opens, the zoom changes, or
//     a menu changes which connections are true;
//   - 30 times a second only the live areas are redrawn: the two graphs, the marks beside the Phase faders (where notes and
//     CV have moved them), the routing's lamps, the LFOs' lamps and the output lights;
//   - a value text only when it changes. Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class DualApfPanel : public juce::Component, private juce::Timer
{
public:
    explicit DualApfPanel (DualApfAudioProcessor&);
    ~DualApfPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    DaMenu& getZoomMenu() { return *zoomMenu; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();
    std::vector<DaMenu*> getMenus();
    // A knob: where it sits, its arc's radius, its label, whether it is bipolar (a dot at the top), the room for its
    // value, below it.
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float room; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);   // where its value is drawn
    static juce::Rectangle<int> faderValueArea (int channel);
    static juce::Rectangle<int> presetArea();
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (DualApfPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        DualApfPanel& owner;
    };

    void timerCallback() override;
    DaKnob& knob (const KnobInfo&);
    DaSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, DaSegments::Kind kind);
    DaMenu& menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r);
    void paintBackdrop (juce::Graphics&);
    void paintRouting (juce::Graphics&);
    void paintFlowLines (juce::Graphics&);
    void paintGraphs (juce::Graphics&);
    void dim (juce::Component*, bool dimmed);
    juce::Component* findChildById (const char* id) const;
    juce::String valueText (const char* id) const;
    int backdropKey() const;

    DualApfAudioProcessor& proc;
    DaLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<DaKnob>> knobs;
    std::vector<std::unique_ptr<DaSegments>> segments;
    std::vector<std::unique_ptr<DaMenu>> menus;
    std::unique_ptr<DaFader> faders[2];
    DaMenu* zoomMenu = nullptr;
    DaMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    da::Params shown;
    int shownKey = -1;
    float meterIn[2] = {}, meterOut[2] = {};
    juce::StringArray shownValues;          // each knob's value text as last drawn (+ whether dimmed)
    juce::String shownFader[2];
    int shownPreset = -1;
};

class DualApfAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DualApfAudioProcessorEditor (DualApfAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    DualApfPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    DualApfAudioProcessor& proc;
    DualApfPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DualApfAudioProcessorEditor)
};
