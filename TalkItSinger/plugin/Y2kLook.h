#pragma once

// The look of Talk It! as OpenTalkIt redraws it (OpenTalkIt/App.axaml): a
// purple chrome case, pastel bubble buttons, cream text, round radio dots,
// Comic Sans. Drawn, not bitmaps.

#include <juce_gui_basics/juce_gui_basics.h>

namespace y2k
{
const juce::Colour deepPurple { 0xff1d0e3c };
const juce::Colour purple { 0xff4b2a8a };
const juce::Colour light { 0xff8562c5 };
const juce::Colour cream { 0xfffff7d6 };
const juce::Colour highlight { 0xffffe066 };
const juce::Colour ink { 0xff2a134e };
const juce::Colour inner { 0xff331956 };
const juce::Colour radioDot { 0xff2c7f8c };

/** The 20 personalities' bubble colours, in the app's order. */
juce::Colour personalityColour (int index);

/** Comic Sans, bold unless asked otherwise. */
juce::FontOptions font (float height, bool bold = true);

/** The case's chrome and a panel's gradient. */
void drawCase (juce::Graphics&, juce::Rectangle<float> area);
void drawPanel (juce::Graphics&, juce::Rectangle<float> area);
/** A small cream heading, centred, in capitals. */
void drawHeading (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area);

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& background,
                               bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool down, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
};

/** The big round "Talk It!" button. */
class TalkButton final : public juce::Button
{
public:
    TalkButton() : juce::Button ("Talk It!") {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** A round button with a triangle, up or down (the original's pitch and speed arrows). */
class ArrowButton final : public juce::Button
{
public:
    explicit ArrowButton (bool pointsUp) : juce::Button (pointsUp ? "up" : "down"), up (pointsUp) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool up;
};
} // namespace y2k
