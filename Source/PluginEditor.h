#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"
#include "RackStyle.h"
#include "ReferenceView.h"

class StimmeAudioProcessorEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit StimmeAudioProcessorEditor (StimmeAudioProcessor&);
    ~StimmeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void openReference (const juce::File&);                          // auch für Tests
    void updateReference();

private:
    void setupButton (juce::TextButton&, const juce::String& text, const juce::String& tip, std::function<void()>);
    void chooseReference();
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // LED-Kette für die Absenkung des De-Essers
    struct LedMeter : public juce::Component
    {
        float db = 0.0f;
        void paint (juce::Graphics&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<SliderAttachment> attachment; bool big = false; };

    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big, const juce::String& steps = {});
    void setupSwitch (juce::ToggleButton& b, const juce::String& paramID, const juce::String& onText, const juce::String& offText, juce::Colour lamp);
    void timerCallback() override;
    void renderPanel();

    StimmeAudioProcessor& proc;
    RackLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ToggleButton listenSwitch, tubeSwitch;
    LedMeter dsMeter;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;
    VuMeter vu { lnf, "GR" };

    static constexpr int rackW = 1280, rackH = 748;
    juce::Rectangle<int> nameplate, vuBezel, tagArea;
    std::array<juce::Rectangle<int>, 8> sections;
    juce::Rectangle<int> ledBezel, viewBezel, listenLabel;
    ReferenceView refView { proc, lnf };
    juce::TextButton loadBtn, singBtn, beforeBtn;
    std::array<juce::TextButton, 3> monitorBtns;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 700 };
    int seen = -1;
    std::array<juce::Rectangle<int>, 2> switchLabels;
    juce::Image panelImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StimmeAudioProcessorEditor)
};
