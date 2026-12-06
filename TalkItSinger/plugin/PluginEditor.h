#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

/** The lyrics as syllables, line by line; the next one to sing is lit, a click picks it. */
class LyricsView final : public juce::Component
{
public:
    explicit LyricsView (TalkItSingerProcessor&);

    /** Re-reads the lyrics and the cursor; true when the cursor moved. */
    bool refresh();
    /** Lays the syllables out for `width` and takes the height they need. */
    void layOut (int width);
    /** Where the next syllable is drawn. */
    juce::Rectangle<int> cursorArea() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Box
    {
        juce::Rectangle<float> area;
        int index = 0;
        bool hyphenAfter = false;
    };
    struct LineLabel
    {
        juce::Rectangle<float> area;
        int number = 0;
    };

    TalkItSingerProcessor& singer;
    std::shared_ptr<const TalkItSingerProcessor::Score> score;
    int cursor = -1;
    std::vector<Box> boxes;
    std::vector<LineLabel> labels;
};

/** Phase 2 editor: the text, the syllables it makes, how notes sing them, the voice. */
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
    void layOutLyrics();

    TalkItSingerProcessor& singer;

    juce::Label title;
    juce::TextEditor textEditor;
    LyricsView lyricsView { singer };
    juce::Viewport lyricsViewport;
    juce::ComboBox modeBox, playBox, voiceBox;
    juce::ToggleButton naturalButton { "Natural intonation" };
    juce::Slider releaseSlider, gainSlider;
    juce::Label modeLabel, playLabel, voiceLabel, releaseLabel, gainLabel, statusLabel, helpLabel;

    bool textPending = false;
    juce::uint32 textChangedAt = 0;

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<ComboAttachment> playAttachment, voiceAttachment;
    std::unique_ptr<ButtonAttachment> naturalAttachment;
    std::unique_ptr<SliderAttachment> releaseAttachment, gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkItSingerEditor)
};
