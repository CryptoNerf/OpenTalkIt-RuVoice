#pragma once

#include "PluginProcessor.h"
#include "Y2kLook.h"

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

/** A labelled knob bound to a parameter. */
struct Knob
{
    Knob (TalkItSingerProcessor&, const juce::String& parameterId, const juce::String& label, const juce::String& unit,
          juce::Component& owner);

    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** A titled column of round radio buttons, like the original's Pitch quality and Vocal effort. */
class RadioGroup final : public juce::Component
{
public:
    RadioGroup (const juce::String& title, const juce::StringArray& items, std::function<void (int)> picked);

    void setSelected (int index);
    /** Room below the buttons for one more control (a checkbox), its height. */
    juce::Rectangle<int> spare() const { return spareArea; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String title;
    juce::OwnedArray<juce::ToggleButton> buttons;
    std::function<void (int)> onPick;
    juce::Rectangle<int> spareArea;
};

/** Talk It! as a singing instrument: the original program's case, personalities and controls around the lyrics. */
class TalkItSingerEditor final : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit TalkItSingerEditor (TalkItSingerProcessor&);
    ~TalkItSingerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyText();
    void layOutLyrics();
    int choiceIndex (const juce::String& id) const;
    void setChoice (const juce::String& id, int index);

    TalkItSingerProcessor& singer;
    y2k::Look look; // before the components that use it

    std::array<juce::TextButton, 20> personalities;
    y2k::ArrowButton speedUp { true }, speedDown { false };
    RadioGroup language, effort, play, character;
    juce::ToggleButton naturalButton { "Natural intonation" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> naturalAttachment;
    juce::ComboBox presetBox, sourceBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttachment;

    juce::TextEditor textEditor;
    LyricsView lyricsView { singer };
    juce::Viewport lyricsViewport;
    juce::Label statusLabel, helpLabel;
    y2k::TalkButton talkButton;
    juce::TextButton stopButton { "Stop" };

    Knob attack { singer, "attack", "Attack", " ms", *this };
    Knob release { singer, "release", "Release", " ms", *this };
    Knob glide { singer, "glide", "Glide", " ms", *this };
    Knob bendRange { singer, "bendRange", "Bend", " st", *this };
    Knob velocity { singer, "velocity", "Velocity", " %", *this };
    Knob vibratoDepth { singer, "vibratoDepth", "Depth", " ct", *this };
    Knob vibratoRate { singer, "vibratoRate", "Rate", " Hz", *this };
    Knob vibratoDelay { singer, "vibratoDelay", "Delay", " ms", *this };
    Knob gain { singer, "gain", "Gain", " dB", *this };

    // Laid out in resized(), drawn in paint().
    juce::Rectangle<float> caseArea, personalityPanel, optionsPanel, textPanel, knobPanel;
    juce::Rectangle<float> noteDisplay, speedDisplay;
    juce::Rectangle<float> personalityHeading, noteHeading, speedHeading, presetHeading, sourceHeading, textHeading;
    juce::Rectangle<float> notesHeading, vibratoHeading, outputHeading;
    juce::String noteText, speedText;
    int shownProgram = -1;

    bool textPending = false;
    juce::uint32 textChangedAt = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkItSingerEditor)
};
