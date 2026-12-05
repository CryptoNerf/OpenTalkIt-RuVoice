#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

/** Phase 0 editor: the text, how to read it, the voice and three knobs. */
class TalkItSingerEditor final : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit TalkItSingerEditor (TalkItSingerProcessor&);
    ~TalkItSingerEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyText();

    TalkItSingerProcessor& singer;

    juce::Label title;
    juce::TextEditor textEditor;
    juce::ComboBox modeBox, voiceBox;
    juce::ToggleButton naturalButton { "Natural intonation" };
    juce::Slider releaseSlider, gainSlider;
    juce::Label modeLabel, voiceLabel, releaseLabel, gainLabel, statusLabel;

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<ComboAttachment> voiceAttachment;
    std::unique_ptr<ButtonAttachment> naturalAttachment;
    std::unique_ptr<SliderAttachment> releaseAttachment, gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkItSingerEditor)
};
