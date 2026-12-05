#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff1d2733 };
const juce::Colour accent { 0xfff2c14e };

void setUpLabel (juce::Label& label, const juce::String& text, juce::Component& owner)
{
    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.75f));
    owner.addAndMakeVisible (label);
}

void setUpKnob (juce::Slider& slider, juce::Component& owner)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    owner.addAndMakeVisible (slider);
}
} // namespace

TalkItSingerEditor::TalkItSingerEditor (TalkItSingerProcessor& p)
    : AudioProcessorEditor (p), singer (p)
{
    title.setText ("TalkIt Singer", juce::dontSendNotification);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, accent);
    addAndMakeVisible (title);

    textEditor.setMultiLine (true, true);
    textEditor.setReturnKeyStartsNewLine (true);
    textEditor.setFont (juce::FontOptions (16.0f));
    textEditor.setText (singer.getText(), juce::dontSendNotification);
    // Convert once typing pauses, not on every key.
    textEditor.onTextChange = [this] { startTimer (400); };
    addAndMakeVisible (textEditor);

    setUpLabel (modeLabel, "Text is", *this);
    modeBox.addItemList ({ "English text", "Spanish text", "SoftVoice phonemes" }, 1);
    modeBox.setSelectedItemIndex ((int) singer.getTextMode(), juce::dontSendNotification);
    modeBox.onChange = [this] { applyText(); };
    addAndMakeVisible (modeBox);

    setUpLabel (voiceLabel, "Voice", *this);
    voiceBox.addItemList (TalkItSingerProcessor::voiceNames, 1);
    addAndMakeVisible (voiceBox);
    voiceAttachment = std::make_unique<ComboAttachment> (singer.parameters, "voice", voiceBox);

    addAndMakeVisible (naturalButton);
    naturalAttachment = std::make_unique<ButtonAttachment> (singer.parameters, "natural", naturalButton);

    setUpLabel (releaseLabel, "Release", *this);
    setUpKnob (releaseSlider, *this);
    releaseAttachment = std::make_unique<SliderAttachment> (singer.parameters, "release", releaseSlider);

    setUpLabel (gainLabel, "Gain", *this);
    setUpKnob (gainSlider, *this);
    gainAttachment = std::make_unique<SliderAttachment> (singer.parameters, "gain", gainSlider);

    statusLabel.setJustificationType (juce::Justification::topLeft);
    statusLabel.setFont (juce::FontOptions (13.0f));
    statusLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
    statusLabel.setText (singer.getStatus(), juce::dontSendNotification);
    addAndMakeVisible (statusLabel);

    setResizable (true, true);
    setResizeLimits (520, 380, 1400, 1000);
    setSize (640, 440);
}

void TalkItSingerEditor::applyText()
{
    stopTimer();
    singer.setText (textEditor.getText(),
                       (TalkItSingerProcessor::TextMode) juce::jmax (0, modeBox.getSelectedItemIndex()));
    statusLabel.setText (singer.getStatus(), juce::dontSendNotification);
}

void TalkItSingerEditor::timerCallback()
{
    applyText();
}

void TalkItSingerEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void TalkItSingerEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (32));
    area.removeFromTop (8);

    auto controls = area.removeFromRight (190);
    area.removeFromRight (16);

    statusLabel.setBounds (area.removeFromBottom (64));
    area.removeFromBottom (8);
    textEditor.setBounds (area);

    auto row = [&controls] (int height) { auto r = controls.removeFromTop (height); controls.removeFromTop (6); return r; };
    modeLabel.setBounds (row (18));
    modeBox.setBounds (row (26));
    voiceLabel.setBounds (row (18));
    voiceBox.setBounds (row (26));
    naturalButton.setBounds (row (24));
    auto knobs = row (110);
    auto left = knobs.removeFromLeft (knobs.getWidth() / 2);
    releaseLabel.setBounds (left.removeFromTop (18));
    releaseSlider.setBounds (left);
    gainLabel.setBounds (knobs.removeFromTop (18));
    gainSlider.setBounds (knobs);
}
