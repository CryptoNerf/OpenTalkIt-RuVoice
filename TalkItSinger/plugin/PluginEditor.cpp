#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff1d2733 };
const juce::Colour panel { 0xff26323f };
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

const juce::FontOptions syllableFont { 15.0f };
} // namespace

//==============================================================================
LyricsView::LyricsView (TalkItSingerProcessor& p) : singer (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

bool LyricsView::refresh()
{
    const auto latest = singer.getScore();
    const auto latestCursor = singer.getCursor();
    const bool newScore = latest != score;
    const bool moved = latestCursor != cursor;
    score = latest;
    cursor = latestCursor;
    if (newScore)
        layOut (getWidth());
    if (newScore || moved)
        repaint();
    return moved || newScore;
}

void LyricsView::layOut (int width)
{
    boxes.clear();
    labels.clear();
    const juce::Font font (syllableFont);
    const float lineHeight = 24.0f, labelWidth = 26.0f, margin = 6.0f;
    float y = margin;
    if (score != nullptr)
    {
        const auto& syllables = score->lyrics.syllables;
        const auto& starts = score->lyrics.lineStarts;
        for (size_t line = 0; line < starts.size(); ++line)
        {
            const auto first = (size_t) starts[line];
            const auto last = line + 1 < starts.size() ? (size_t) starts[line + 1] : syllables.size();
            labels.push_back ({ { margin, y, labelWidth - 4.0f, lineHeight }, (int) line + 1 });
            float x = margin + labelWidth;
            for (auto i = first; i < last; ++i)
            {
                const auto& s = syllables[i];
                const float w = juce::GlyphArrangement::getStringWidth (font, juce::String::fromUTF8 (s.display.c_str())) + 8.0f;
                if (s.startsWord && i != first)
                    x += 8.0f;
                if (x + w > (float) width - margin && x > margin + labelWidth)
                {
                    x = margin + labelWidth;
                    y += lineHeight;
                }
                const bool hyphen = i + 1 < last && ! syllables[i + 1].startsWord;
                boxes.push_back ({ { x, y + 2.0f, w, lineHeight - 4.0f }, (int) i, hyphen });
                x += w + (hyphen ? 8.0f : 0.0f);
            }
            y += lineHeight + 4.0f;
        }
    }
    setSize (width, juce::jmax (40, (int) std::ceil (y + margin)));
}

juce::Rectangle<int> LyricsView::cursorArea() const
{
    for (const auto& box : boxes)
        if (box.index == cursor)
            return box.area.getSmallestIntegerContainer();
    return {};
}

void LyricsView::paint (juce::Graphics& g)
{
    g.fillAll (panel);
    g.setFont (syllableFont);
    if (boxes.empty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawText ("No syllables yet.", getLocalBounds().reduced (8), juce::Justification::topLeft);
        return;
    }
    for (const auto& label : labels)
    {
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawText (juce::String (label.number), label.area, juce::Justification::centredRight);
    }
    for (const auto& box : boxes)
    {
        const auto& s = score->lyrics.syllables[(size_t) box.index];
        if (box.index == cursor)
        {
            g.setColour (accent);
            g.fillRoundedRectangle (box.area, 4.0f);
            g.setColour (background);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (box.index < cursor ? 0.45f : 0.9f));
        }
        g.drawText (juce::String::fromUTF8 (s.display.c_str()), box.area, juce::Justification::centred);
        if (box.hyphenAfter)
        {
            g.setColour (juce::Colours::white.withAlpha (0.3f));
            g.drawText ("-", box.area.withX (box.area.getRight()).withWidth (8.0f), juce::Justification::centred);
        }
    }
}

void LyricsView::mouseDown (const juce::MouseEvent& event)
{
    for (const auto& box : boxes)
        if (box.area.contains (event.position))
        {
            singer.requestCursor (box.index);
            return;
        }
}

//==============================================================================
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
    textEditor.onTextChange = [this] {
        textPending = true;
        textChangedAt = juce::Time::getMillisecondCounter();
    };
    addAndMakeVisible (textEditor);

    lyricsViewport.setViewedComponent (&lyricsView, false);
    lyricsViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (lyricsViewport);

    setUpLabel (modeLabel, "Text is", *this);
    // Item id = TextMode + 1, so the list can be in any order.
    using Mode = TalkItSingerProcessor::TextMode;
    modeBox.addItem (juce::String::fromUTF8 ("Русский текст"), (int) Mode::Russian + 1);
    modeBox.addItem ("English text", (int) Mode::English + 1);
    modeBox.addItem ("Spanish text", (int) Mode::Spanish + 1);
    modeBox.addItem ("SoftVoice phonemes", (int) Mode::Phonemes + 1);
    modeBox.setSelectedId ((int) singer.getTextMode() + 1, juce::dontSendNotification);
    modeBox.onChange = [this] { applyText(); };
    addAndMakeVisible (modeBox);

    setUpLabel (playLabel, "Each note sings", *this);
    playBox.addItemList ({ "Next syllable", "Whole text" }, 1);
    addAndMakeVisible (playBox);
    playAttachment = std::make_unique<ComboAttachment> (singer.parameters, "play", playBox);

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

    helpLabel.setJustificationType (juce::Justification::topLeft);
    helpLabel.setFont (juce::FontOptions (12.0f));
    helpLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.5f));
    helpLabel.setText (juce::String::fromUTF8 ("Each note sings the lit syllable. Playback start or a loop goes back to the first. "
                       "Click a syllable to sing it next. MIDI notes 0-11 (C-2..B-2 in Ableton, C0..B0 in "
                       "FL Studio) jump to lines 1-12. Russian: + before a vowel sets the stress (мук+а)."),
                       juce::dontSendNotification);
    addAndMakeVisible (helpLabel);

    setResizable (true, true);
    setResizeLimits (600, 460, 1600, 1200);
    setSize (760, 560);
    lyricsView.refresh();
    layOutLyrics();
    startTimerHz (30);
}

void TalkItSingerEditor::applyText()
{
    textPending = false;
    singer.setText (textEditor.getText(),
                    (TalkItSingerProcessor::TextMode) juce::jmax (0, modeBox.getSelectedId() - 1));
    statusLabel.setText (singer.getStatus(), juce::dontSendNotification);
}

void TalkItSingerEditor::layOutLyrics()
{
    lyricsView.layOut (lyricsViewport.getMaximumVisibleWidth());
}

void TalkItSingerEditor::timerCallback()
{
    if (textPending && juce::Time::getMillisecondCounter() - textChangedAt > 400)
        applyText();

    if (lyricsView.refresh())
    {
        // Keep the next syllable in sight.
        const auto area = lyricsView.cursorArea();
        const auto view = lyricsViewport.getViewArea();
        if (! area.isEmpty() && ! view.contains (area))
            lyricsViewport.setViewPosition (0, juce::jmax (0, area.getY() - 8));
    }

    const bool wholeText = playBox.getSelectedItemIndex() == (int) TalkItSingerProcessor::PlayMode::WholeText;
    naturalButton.setEnabled (wholeText);
    releaseSlider.setEnabled (wholeText);
    releaseLabel.setEnabled (wholeText);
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

    auto controls = area.removeFromRight (200);
    area.removeFromRight (16);

    statusLabel.setBounds (area.removeFromBottom (40));
    area.removeFromBottom (6);
    textEditor.setBounds (area.removeFromTop (area.getHeight() * 2 / 5));
    area.removeFromTop (8);
    lyricsViewport.setBounds (area);
    layOutLyrics();

    auto row = [&controls] (int height) { auto r = controls.removeFromTop (height); controls.removeFromTop (6); return r; };
    modeLabel.setBounds (row (18));
    modeBox.setBounds (row (26));
    playLabel.setBounds (row (18));
    playBox.setBounds (row (26));
    voiceLabel.setBounds (row (18));
    voiceBox.setBounds (row (26));
    naturalButton.setBounds (row (24));
    auto knobs = row (110);
    auto left = knobs.removeFromLeft (knobs.getWidth() / 2);
    releaseLabel.setBounds (left.removeFromTop (18));
    releaseSlider.setBounds (left);
    gainLabel.setBounds (knobs.removeFromTop (18));
    gainSlider.setBounds (knobs);
    helpLabel.setBounds (controls);
}
