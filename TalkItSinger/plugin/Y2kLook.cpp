#include "Y2kLook.h"

namespace y2k
{
juce::Colour personalityColour (int index)
{
    static const juce::uint32 colours[] = {
        0xffffb3d9, 0xffff9e80, 0xffffcb80, 0xffffee80, 0xffccee80, 0xffa3e0a3, 0xff80e0b3, 0xff80d9d9,
        0xff80c9ee, 0xff80a3ff, 0xffa0a0ff, 0xffb39ee8, 0xffc99ee8, 0xffde9ee8, 0xffe89ecf, 0xffffa3a3,
        0xffffca9e, 0xffffd96b, 0xffc9e6b3, 0xff9ee8d9,
    };
    return juce::Colour (colours[(size_t) juce::jlimit (0, 19, index)]);
}

juce::FontOptions font (float height, bool bold)
{
    return juce::FontOptions ("Comic Sans MS", height, bold ? juce::Font::bold : juce::Font::plain);
}

void drawCase (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Chrome: light at the top, deep purple at the bottom, a yellow rim.
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff8f6ed1), area.getY(), deepPurple, area.getBottom()));
    g.fillRoundedRectangle (area, 22.0f);
    g.setColour (highlight);
    g.drawRoundedRectangle (area.reduced (1.5f), 22.0f, 3.0f);
    const auto body = area.reduced (9.0f);
    g.setColour (inner);
    g.fillRoundedRectangle (body, 18.0f);
    g.setColour (light.withAlpha (0.5f));
    g.drawRoundedRectangle (body, 18.0f, 1.5f);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6340a5), area.getY(), juce::Colour (0xff33195e),
                                                       area.getBottom()));
    g.fillRoundedRectangle (area, 14.0f);
    g.setColour (light);
    g.drawRoundedRectangle (area.reduced (0.75f), 14.0f, 1.5f);
}

void drawHeading (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area)
{
    g.setColour (cream);
    g.setFont (font (12.0f));
    g.drawText (text.toUpperCase(), area, juce::Justification::centred);
}

//==============================================================================
Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, inner);
    setColour (juce::PopupMenu::textColourId, cream);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, highlight);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::ComboBox::textColourId, cream);
    setColour (juce::ComboBox::arrowColourId, highlight);
    setColour (juce::Label::textColourId, cream);
    setColour (juce::TextEditor::textColourId, ink);
    setColour (juce::TextEditor::highlightColourId, highlight.withAlpha (0.6f));
    setColour (juce::TextEditor::highlightedTextColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::ToggleButton::textColourId, cream);
    setColour (juce::Slider::textBoxTextColourId, ink);
    setColour (juce::Slider::textBoxBackgroundColourId, cream);
    setColour (juce::Slider::textBoxOutlineColourId, ink);
    setColour (juce::ScrollBar::thumbColourId, light);
    setColour (juce::ResizableWindow::backgroundColourId, deepPurple);
}

juce::Font Look::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::Font (font (juce::jmin (13.0f, (float) buttonHeight * 0.5f)));
}

juce::Font Look::getLabelFont (juce::Label& label)
{
    return juce::Font (font (label.getFont().getHeight(), true));
}

juce::Font Look::getComboBoxFont (juce::ComboBox&)
{
    return juce::Font (font (13.0f));
}

juce::Font Look::getPopupMenuFont()
{
    return juce::Font (font (14.0f));
}

juce::Label* Look::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (juce::Font (font (12.0f)));
    label->setJustificationType (juce::Justification::centred);
    label->setColour (juce::Label::textColourId, ink);
    label->setColour (juce::Label::backgroundColourId, cream);
    label->setColour (juce::Label::outlineColourId, ink);
    return label;
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                                 bool highlighted, bool down)
{
    // A bubble: the button's own colour, an ink rim, yellow when chosen or under the mouse.
    auto area = button.getLocalBounds().toFloat().reduced (2.0f);
    const float corner = juce::jmin (14.0f, area.getHeight() * 0.45f);
    g.setColour (down ? background.darker (0.15f) : background);
    g.fillRoundedRectangle (area, corner);
    // A soft shine on the upper half.
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.35f), area.getY(),
                                                       juce::Colours::white.withAlpha (0.0f), area.getCentreY()));
    g.fillRoundedRectangle (area.withHeight (area.getHeight() * 0.5f).reduced (3.0f, 1.0f), corner * 0.8f);
    const bool chosen = button.getToggleState();
    g.setColour (chosen || highlighted ? highlight : ink);
    g.drawRoundedRectangle (area, corner, chosen ? 3.0f : 2.0f);
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    // The original's round radio dots, a checkbox too.
    const auto area = button.getLocalBounds().toFloat();
    const float size = juce::jmin (18.0f, area.getHeight() - 4.0f);
    const juce::Rectangle<float> dot (area.getX() + 2.0f, area.getCentreY() - size / 2.0f, size, size);
    g.setColour (highlighted ? highlight : cream);
    g.drawEllipse (dot, 2.0f);
    if (button.getToggleState())
    {
        g.setColour (cream);
        g.fillEllipse (dot.reduced (3.0f));
        g.setColour (radioDot);
        g.fillEllipse (dot.reduced (5.0f));
    }
    g.setColour (button.isEnabled() ? cream : cream.withAlpha (0.4f));
    g.setFont (font (13.0f));
    g.drawText (button.getButtonText(), area.withTrimmedLeft (size + 10.0f), juce::Justification::centredLeft);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                             float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + position * (endAngle - startAngle);

    // The track, then the value in yellow.
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius - 2.0f, radius - 2.0f, 0.0f, startAngle, endAngle, true);
    g.setColour (ink);
    g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path value;
    value.addCentredArc (centre.x, centre.y, radius - 2.0f, radius - 2.0f, 0.0f, startAngle, angle, true);
    g.setColour (highlight);
    g.strokePath (value, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // A cream cap with a shine and an ink pointer.
    const float cap = radius - 8.0f;
    const juce::Rectangle<float> knob (centre.x - cap, centre.y - cap, cap * 2.0f, cap * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, centre.x, centre.y - cap, juce::Colour (0xffe8dcb0),
                                             centre.x, centre.y + cap, false));
    g.fillEllipse (knob);
    g.setColour (ink);
    g.drawEllipse (knob, 2.0f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-2.0f, -cap + 3.0f, 4.0f, cap * 0.55f, 2.0f);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
}

void Look::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (1.0f);
    g.setColour (ink);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (box.hasKeyboardFocus (true) ? highlight : light);
    g.drawRoundedRectangle (area, 10.0f, 2.0f);
    // A small yellow triangle.
    juce::Path arrow;
    const float cx = (float) width - 14.0f, cy = (float) height * 0.5f;
    arrow.addTriangle (cx - 5.0f, cy - 2.5f, cx + 5.0f, cy - 2.5f, cx, cy + 3.5f);
    g.setColour (highlight);
    g.fillPath (arrow);
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void Look::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor&)
{
    g.setColour (cream);
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), 8.0f);
}

void Look::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.hasKeyboardFocus (true) ? highlight : ink);
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (1.0f), 8.0f, 2.0f);
}

//==============================================================================
void TalkButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (3.0f);
    const auto centre = area.getCentre();
    juce::ColourGradient fill (juce::Colour (0xffc7a9f0), centre.x, area.getY() + area.getHeight() * 0.35f,
                               ink, centre.x + area.getWidth() * 0.6f, area.getBottom(), true);
    fill.addColour (0.6, juce::Colour (0xff6d42b8));
    g.setGradientFill (fill);
    const float corner = area.getHeight() / 2.0f;
    g.fillRoundedRectangle (down ? area.reduced (1.5f) : area, corner);
    g.setColour (highlighted ? juce::Colours::white : highlight);
    g.drawRoundedRectangle (area, corner, 3.0f);
    g.setColour (cream);
    g.setFont (font (juce::jmin (26.0f, area.getHeight() * 0.42f)));
    g.drawText (getButtonText(), area, juce::Justification::centred);
}

void ArrowButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (down ? light.darker (0.2f) : light);
    g.fillEllipse (area);
    g.setColour (highlighted ? highlight : ink);
    g.drawEllipse (area, 2.0f);
    const auto c = area.getCentre();
    const float s = area.getWidth() * 0.22f;
    juce::Path triangle;
    if (up)
        triangle.addTriangle (c.x - s, c.y + s * 0.6f, c.x + s, c.y + s * 0.6f, c.x, c.y - s * 0.8f);
    else
        triangle.addTriangle (c.x - s, c.y - s * 0.6f, c.x + s, c.y - s * 0.6f, c.x, c.y + s * 0.8f);
    g.setColour (ink);
    g.fillPath (triangle);
}
} // namespace y2k
