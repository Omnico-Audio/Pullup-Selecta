#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace Col
{
const juce::Colour bg { 0xff121212 }, panel { 0xff1b1b1b }, off { 0xff272727 }, edge { 0xff2f2f2f },
                   gold { 0xffd9a441 }, gold2 { 0xfff3c969 }, ink { 0xffececec }, mute { 0xff8a8a8a };
inline juce::Colour family (int f)
{
    static const juce::Colour c[] { juce::Colour (0xffd9a441), juce::Colour (0xffc9c2b4), juce::Colour (0xffe0795a), juce::Colour (0xff8fb07a) };
    return c[juce::jlimit (0, 3, f)];
}
}

class SelectaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SelectaLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
};

class PullupSelectaEditor;

/** The 16-row arrangement grid. */
class GridView : public juce::Component
{
public:
    explicit GridView (PullupSelectaEditor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refreshControls();
    int rowAt (int y) const;

    static constexpr int nameW = 118, resW = 112, msW = 60, rowH = 28, headH = 22;

private:
    int rowTop (int r) const { return headH * (r / 8 + 1) + rowH * r; }
    juce::Rectangle<int> stepsArea (int r) const;
    PullupSelectaEditor& ed;
    // Click-and-drag on a hit: up raises its velocity, down lowers it. A click without a drag toggles.
    int dragRow = -1, dragIdx = -1, dragStartVel = 100;
    bool dragCreated = false, dragMoved = false;
    std::array<juce::ComboBox, ps::kPads> res;
    std::array<juce::TextButton, ps::kPads> muteB, soloB;
};

class WaveView : public juce::Component
{
public:
    explicit WaveView (PullupSelectaEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
private:
    PullupSelectaEditor& ed;
};

class PullupSelectaEditor : public juce::AudioProcessorEditor,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer
{
public:
    explicit PullupSelectaEditor (PullupSelectaProcessor&);
    ~PullupSelectaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    friend class GridView;
    PullupSelectaProcessor& proc;
    int selPad = 0, selStep = -1, page = 0, nameCheck = 0;
    bool bankBOpen = true;

    ps::Pattern& pattern() { return proc.patterns[(size_t) proc.sequencer.currentSlot()]; }
    void selectPad (int pad, bool hear);
    void selectStep (int pad, int idx);
    void toggleStep (int pad, int idx);
    void refreshAll();
    void refreshPanel();
    void showMessage (const juce::String&);
    void loadFiles (int startPad, const juce::Array<juce::File>& items);

private:
    void timerCallback() override;
    void buildTopBar();
    void buildPanel();
    void layoutPanel (juce::Rectangle<int>);
    void setTab (int t);
    void stepPreset (int d);
    void loadPresetFromCombo();
    void updatePresetCombo();
    void rebuildPresetMenu();
    void writePreset();
    void duplicatePreset();
    void renamePreset();
    void deletePreset();
    void saveAs (const juce::String& name);
    void showPresetContextMenu();
    void mutate();
    void autoBankB();
    void setBankBOpen (bool open);
    juce::String defaultSaveName() const;
    void askName (const juce::String& title, const juce::String& message, const juce::String& initial, const juce::String& okText,
                  std::function<void (const juce::String&)> onOk);
    void confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> onOk);
    void mouseDown (const juce::MouseEvent&) override;
    juce::StringArray userNames;
    juce::String lastShownName;
    juce::TextButton writeB { "Write" }, mutateB { "Mutate" };
    juce::Slider sliceFade;
    juce::Label sliceFadeL;

    SelectaLookAndFeel lnf;

    // top bar
    juce::TextButton playB { "Play" }, fillB { "Fill" }, prevPreset { juce::String::fromUTF8 ("\xe2\x96\xb2") }, nextPreset { juce::String::fromUTF8 ("\xe2\x96\xbc") }, reseedB { "Reseed" };
    juce::Slider bpm, grooveAmt, humanize, skip, master;
    juce::Label bpmL, grooveAmtL, humanizeL, skipL, masterL, hostL, patternL, barL;
    std::array<juce::TextButton, ps::kSlots> slots;
    std::array<juce::TextButton, 4> pages;
    juce::ComboBox lengthBox, grooveBox, presetBox, fillBox, autoFillBox;
    juce::ToggleButton feelT { "Set tempo and swing" }, compT { "Bus comp" }, followT { "Follow" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> grooveAmtA, humanizeA, skipA, masterA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> grooveA, fillA, autoFillA;
    int lastFillShown = -1;
    bool wasFillPlaying = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compA;

    GridView grid { *this };
    WaveView wave { *this };

    // bottom panel
    struct Knob
    {
        juce::Slider s;
        juce::Label l;
    };
    std::array<juce::TextButton, 3> tabs;
    int tab = 0;
    juce::Label panelTitle, message, lockInfo;
    std::vector<std::unique_ptr<Knob>> padKnobs, stepKnobs, mixKnobs;
    juce::ComboBox filterBox, vintageBox, modeBox, slicesBox, condBox, sliceSelBox, chokeBox, familyBox;
    juce::ToggleButton reverseT { "Reverse" }, sliceT { "Slice mode" }, accentT { "Accent" }, grooveT { "Follow groove" };
    juce::TextButton loadB { "Load sample..." }, resetB { "Use placeholder" }, clearLocksB { "Clear locks" }, deleteB { "Delete step" };
    std::unique_ptr<juce::FileChooser> chooser;
    int messageTicks = 0;
    bool refreshing = false;

    Knob* addKnob (std::vector<std::unique_ptr<Knob>>& group, const juce::String& name, double lo, double hi, double step, double mid = 0);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PullupSelectaEditor)
};
