#include "PluginEditor.h"

namespace
{
const juce::FontOptions syllableFont = y2k::font (16.0f, false);
constexpr juce::juce_wchar acute = 0x301;

/** Comic Sans has no room for a combining accent: the text without it, and where it was (-1: none). */
juce::String withoutAccent (const juce::String& text, int& stressed)
{
    stressed = text.indexOfChar (acute) - 1;
    return text.removeCharacters (juce::String::charToString (acute));
}

/** Draws a syllable centred in `area`, its stressed vowel with an accent drawn above it. */
void drawSyllable (juce::Graphics& g, const juce::String& display, juce::Rectangle<float> area)
{
    int stressed = -1;
    const auto text = withoutAccent (display, stressed);
    g.drawText (text, area, juce::Justification::centred);
    if (stressed < 0)
        return;
    const juce::Font font (syllableFont);
    const float total = juce::GlyphArrangement::getStringWidth (font, text);
    const float before = juce::GlyphArrangement::getStringWidth (font, text.substring (0, stressed));
    const float vowel = juce::GlyphArrangement::getStringWidth (font, text.substring (stressed, stressed + 1));
    const float x = area.getCentreX() - total / 2.0f + before + vowel * 0.6f;
    const float top = area.getCentreY() - font.getHeight() * 0.36f;
    g.drawLine (x - 1.0f, top, x + 2.5f, top - 4.5f, 1.6f);
}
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
                int stressed = 0;
                const auto text = withoutAccent (juce::String::fromUTF8 (s.display.c_str()), stressed);
                const float w = juce::GlyphArrangement::getStringWidth (font, text) + 10.0f;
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
    g.fillAll (y2k::ink);
    g.setFont (syllableFont);
    if (boxes.empty())
    {
        g.setColour (y2k::cream.withAlpha (0.5f));
        g.drawText ("No syllables yet.", getLocalBounds().reduced (8), juce::Justification::topLeft);
        return;
    }
    for (const auto& label : labels)
    {
        g.setColour (y2k::light);
        g.drawText (juce::String (label.number), label.area, juce::Justification::centredRight);
    }
    for (const auto& box : boxes)
    {
        const auto& s = score->lyrics.syllables[(size_t) box.index];
        if (box.index == cursor)
        {
            // The next syllable: a yellow bubble.
            g.setColour (y2k::highlight);
            g.fillRoundedRectangle (box.area, 8.0f);
            g.setColour (y2k::ink);
        }
        else
        {
            g.setColour (y2k::cream.withAlpha (box.index < cursor ? 0.45f : 0.95f));
        }
        drawSyllable (g, juce::String::fromUTF8 (s.display.c_str()), box.area);
        if (box.hyphenAfter)
        {
            g.setColour (y2k::light);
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
Knob::Knob (TalkItSingerProcessor& p, const juce::String& id, const juce::String& text, const juce::String& unit,
            juce::Component& owner)
{
    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (y2k::font (13.0f));
    owner.addAndMakeVisible (label);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 18);
    owner.addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.parameters, id, slider);
    slider.setTextValueSuffix (unit);
}

//==============================================================================
RadioGroup::RadioGroup (const juce::String& heading, const juce::StringArray& items, std::function<void (int)> picked)
    : title (heading), onPick (std::move (picked))
{
    for (int i = 0; i < items.size(); ++i)
    {
        auto* button = buttons.add (new juce::ToggleButton (items[i]));
        button->setClickingTogglesState (false);
        button->onClick = [this, i] { if (onPick) onPick (i); };
        addAndMakeVisible (button);
    }
}

void RadioGroup::setSelected (int index)
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void RadioGroup::paint (juce::Graphics& g)
{
    y2k::drawHeading (g, title, getLocalBounds().removeFromTop (18).toFloat());
}

void RadioGroup::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (22);
    // Centred as a column, as in the original.
    const int width = juce::jmin (area.getWidth(), 150);
    area = area.withSizeKeepingCentre (width, area.getHeight());
    for (auto* button : buttons)
        button->setBounds (area.removeFromTop (24));
    spareArea = area.removeFromTop (24);
}

//==============================================================================
TalkItSingerEditor::TalkItSingerEditor (TalkItSingerProcessor& p)
    : AudioProcessorEditor (p), singer (p),
      language ("Language", { juce::String::fromUTF8 ("Русский"), "English", juce::String::fromUTF8 ("Español"), "Phonemes" },
                [this] (int i) {
                    // The list's order: Russian first; TextMode keeps its saved numbers.
                    using Mode = TalkItSingerProcessor::TextMode;
                    static constexpr Mode modes[] = { Mode::Russian, Mode::English, Mode::Spanish, Mode::Phonemes };
                    singer.setText (textEditor.getText(), modes[i]);
                    statusLabel.setText (singer.getStatus(), juce::dontSendNotification);
                }),
      effort ("Vocal effort", { "Normal", "Breathy", "Whispered" }, [this] (int i) { setChoice ("effort", i); }),
      play ("Each note sings", { "Next syllable", "Whole text" }, [this] (int i) { setChoice ("play", i); }),
      character ("Character", { "Raw", "Lo-fi", "Clean" }, [this] (int i) { setChoice ("character", i); })
{
    setLookAndFeel (&look);

    for (int i = 0; i < (int) personalities.size(); ++i)
    {
        auto& button = personalities[(size_t) i];
        button.setButtonText (TalkItSingerProcessor::voiceNames[i]);
        button.setColour (juce::TextButton::buttonColourId, y2k::personalityColour (i));
        button.setColour (juce::TextButton::buttonOnColourId, y2k::personalityColour (i));
        button.onClick = [this, i] { setChoice ("voice", i); };
        addAndMakeVisible (button);
    }

    speedUp.onClick = [this] { setChoice ("consonants", juce::jmin (4, choiceIndex ("consonants") + 1)); };
    speedDown.onClick = [this] { setChoice ("consonants", juce::jmax (0, choiceIndex ("consonants") - 1)); };
    addAndMakeVisible (speedUp);
    addAndMakeVisible (speedDown);

    for (auto* group : { &language, &effort, &play, &character })
        addAndMakeVisible (*group);
    addAndMakeVisible (naturalButton);
    naturalAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (singer.parameters, "natural",
                                                                                                naturalButton);

    for (int i = 0; i < singer.getNumPrograms(); ++i)
        presetBox.addItem (singer.getProgramName (i), i + 1);
    presetBox.onChange = [this] {
        shownProgram = presetBox.getSelectedId() - 1;
        if (shownProgram >= 0 && shownProgram != singer.getCurrentProgram())
            singer.setCurrentProgram (shownProgram);
    };
    addAndMakeVisible (presetBox);
    if (auto* source = dynamic_cast<juce::AudioParameterChoice*> (singer.parameters.getParameter ("source")))
        sourceBox.addItemList (source->choices, 1);
    addAndMakeVisible (sourceBox);
    sourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (singer.parameters, "source",
                                                                                                 sourceBox);

    textEditor.setMultiLine (true, true);
    textEditor.setReturnKeyStartsNewLine (true);
    textEditor.setFont (y2k::font (17.0f, false));
    textEditor.setIndents (8, 6);
    textEditor.setColour (juce::TextEditor::textColourId, y2k::ink);
    textEditor.setText (singer.getText(), juce::dontSendNotification);
    textEditor.applyColourToAllText (y2k::ink);
    // Convert once typing pauses, not on every key.
    textEditor.onTextChange = [this] {
        textPending = true;
        textChangedAt = juce::Time::getMillisecondCounter();
    };
    addAndMakeVisible (textEditor);

    lyricsViewport.setViewedComponent (&lyricsView, false);
    lyricsViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (lyricsViewport);

    talkButton.onClick = [this] {
        applyText();
        singer.requestTalk (true);
    };
    addAndMakeVisible (talkButton);
    stopButton.setColour (juce::TextButton::buttonColourId, y2k::ink);
    stopButton.setColour (juce::TextButton::textColourOffId, y2k::cream);
    stopButton.onClick = [this] { singer.requestTalk (false); };
    addAndMakeVisible (stopButton);

    statusLabel.setJustificationType (juce::Justification::topLeft);
    statusLabel.setFont (y2k::font (13.0f, false));
    statusLabel.setColour (juce::Label::textColourId, y2k::cream.withAlpha (0.8f));
    statusLabel.setText (singer.getStatus(), juce::dontSendNotification);
    statusLabel.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (statusLabel);

    helpLabel.setJustificationType (juce::Justification::topLeft);
    helpLabel.setFont (y2k::font (12.0f, false));
    helpLabel.setColour (juce::Label::textColourId, y2k::cream.withAlpha (0.55f));
    helpLabel.setMinimumHorizontalScale (1.0f);
    helpLabel.setText (juce::String::fromUTF8 ("Each MIDI note sings the lit syllable; click one to sing it next. Playback start or a "
                       "loop goes back to the first. Notes 0-11 (C-2..B-2 in Ableton, C0..B0 in FL Studio) jump to lines 1-12. "
                       "Russian: + before a vowel sets the stress (мук+а). Talk It! speaks the whole text."),
                       juce::dontSendNotification);
    addAndMakeVisible (helpLabel);

    setResizable (true, true);
    setResizeLimits (900, 760, 1600, 1300);
    setSize (1000, 840);
    lyricsView.refresh();
    layOutLyrics();
    timerCallback();
    startTimerHz (30);
}

TalkItSingerEditor::~TalkItSingerEditor()
{
    setLookAndFeel (nullptr);
}

int TalkItSingerEditor::choiceIndex (const juce::String& id) const
{
    return (int) singer.parameters.getRawParameterValue (id)->load();
}

void TalkItSingerEditor::setChoice (const juce::String& id, int index)
{
    auto* parameter = singer.parameters.getParameter (id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) index));
    parameter->endChangeGesture();
}

void TalkItSingerEditor::applyText()
{
    textPending = false;
    singer.setText (textEditor.getText(), singer.getTextMode());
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

    // The parameters may change from the host or a preset: show them.
    const int voice = choiceIndex ("voice");
    for (int i = 0; i < (int) personalities.size(); ++i)
        personalities[(size_t) i].setToggleState (i == voice, juce::dontSendNotification);
    using Mode = TalkItSingerProcessor::TextMode;
    const auto mode = singer.getTextMode();
    language.setSelected (mode == Mode::Russian ? 0 : mode == Mode::English ? 1 : mode == Mode::Spanish ? 2 : 3);
    effort.setSelected (choiceIndex ("effort"));
    play.setSelected (choiceIndex ("play"));
    character.setSelected (choiceIndex ("character"));
    naturalButton.setEnabled (choiceIndex ("play") == (int) TalkItSingerProcessor::PlayMode::WholeText);

    if (const auto program = singer.getCurrentProgram(); program != shownProgram)
    {
        shownProgram = program;
        presetBox.setSelectedId (program + 1, juce::dontSendNotification);
    }

    static const char* const speeds[] = { "Own", "Slow", "Normal", "Fast", "V. fast" };
    const juce::String speed = speeds[juce::jlimit (0, 4, choiceIndex ("consonants"))];
    const int note = singer.getSoundingNote();
    // Ableton's octave numbers: middle C is C3.
    const juce::String noteName = note < 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"))
                                           : juce::MidiMessage::getMidiNoteName (note, true, true, 3);
    if (speed != speedText || noteName != noteText)
    {
        speedText = speed;
        noteText = noteName;
        repaint (noteDisplay.getSmallestIntegerContainer().expanded (2));
        repaint (speedDisplay.getSmallestIntegerContainer().expanded (2));
    }
}

void TalkItSingerEditor::paint (juce::Graphics& g)
{
    g.fillAll (y2k::deepPurple);
    y2k::drawCase (g, caseArea);
    for (const auto& panel : { personalityPanel, optionsPanel, textPanel, knobPanel })
        y2k::drawPanel (g, panel);

    y2k::drawHeading (g, "Personality", personalityHeading);
    y2k::drawHeading (g, "Note", noteHeading);
    y2k::drawHeading (g, "Speed", speedHeading);
    y2k::drawHeading (g, "Preset", presetHeading);
    y2k::drawHeading (g, "Glottal source", sourceHeading);
    y2k::drawHeading (g, "Notes", notesHeading);
    y2k::drawHeading (g, "Vibrato (mod wheel adds more)", vibratoHeading);
    y2k::drawHeading (g, "Output", outputHeading);
    g.setColour (y2k::cream);
    g.setFont (y2k::font (13.0f));
    g.drawText ("Type your text here!", textHeading, juce::Justification::centredLeft);

    // The original's round white displays, for the note sounding and the consonants' speed.
    for (const auto& [area, text] : { std::pair { noteDisplay, noteText }, std::pair { speedDisplay, speedText } })
    {
        g.setColour (y2k::cream);
        g.fillEllipse (area);
        g.setColour (y2k::ink);
        g.drawEllipse (area.reduced (1.0f), 2.5f);
        g.setFont (y2k::font (text.length() > 4 ? 15.0f : 20.0f));
        g.drawText (text, area, juce::Justification::centred);
    }
}

void TalkItSingerEditor::resized()
{
    caseArea = getLocalBounds().toFloat().reduced (6.0f);
    auto content = getLocalBounds().reduced (26);
    const int gap = 10;

    // Personality: the note display, the 20 bubbles, the speed display.
    auto panel = content.removeFromTop (190);
    content.removeFromTop (gap);
    personalityPanel = panel.toFloat();
    auto inside = panel.reduced (12, 8);
    auto left = inside.removeFromLeft (110);
    auto right = inside.removeFromRight (110);
    inside.reduce (8, 0);
    personalityHeading = inside.removeFromTop (20).toFloat();
    const int rowHeight = inside.getHeight() / 4, columnWidth = inside.getWidth() / 5;
    for (int i = 0; i < (int) personalities.size(); ++i)
        personalities[(size_t) i].setBounds (inside.getX() + (i % 5) * columnWidth, inside.getY() + (i / 5) * rowHeight,
                                             columnWidth, rowHeight);
    noteHeading = left.removeFromTop (20).toFloat();
    noteDisplay = left.withSizeKeepingCentre (96, 96).toFloat().withY ((float) left.getY() + 10.0f);
    speedHeading = right.removeFromTop (20).toFloat();
    speedDisplay = right.withSizeKeepingCentre (96, 96).toFloat().withY ((float) right.getY() + 2.0f);
    auto arrows = right.withTrimmedTop (106).withSizeKeepingCentre (80, 34);
    speedDown.setBounds (arrows.removeFromLeft (34));
    speedUp.setBounds (arrows.removeFromRight (34));

    // Options: language, effort, how notes sing, character, preset and source.
    panel = content.removeFromTop (150);
    content.removeFromTop (gap);
    optionsPanel = panel.toFloat();
    inside = panel.reduced (10, 8);
    const int column = inside.getWidth() / 5;
    for (auto* group : { &language, &effort, &play, &character })
        group->setBounds (inside.removeFromLeft (column));
    naturalButton.setBounds (play.getBounds().getX() + play.spare().getX(), play.getBounds().getY() + play.spare().getY(),
                             160, 24);
    auto lists = inside.reduced (6, 0);
    presetHeading = lists.removeFromTop (18).toFloat();
    lists.removeFromTop (4);
    presetBox.setBounds (lists.removeFromTop (28));
    lists.removeFromTop (12);
    sourceHeading = lists.removeFromTop (18).toFloat();
    lists.removeFromTop (4);
    sourceBox.setBounds (lists.removeFromTop (28));

    // Knobs, at the bottom.
    panel = content.removeFromBottom (150);
    content.removeFromBottom (gap);
    knobPanel = panel.toFloat();
    inside = panel.reduced (14, 8);
    const int knobWidth = juce::jmin (96, (inside.getWidth() - 60) / 9);
    const auto group = [&] (juce::Rectangle<float>& heading, std::initializer_list<Knob*> knobs) {
        auto g = inside.removeFromLeft (knobWidth * (int) knobs.size());
        inside.removeFromLeft (30);
        heading = g.removeFromTop (20).toFloat();
        for (auto* k : knobs)
        {
            auto cell = g.removeFromLeft (knobWidth);
            k->label.setBounds (cell.removeFromTop (18));
            k->slider.setBounds (cell);
        }
    };
    group (notesHeading, { &attack, &release, &glide, &bendRange, &velocity });
    group (vibratoHeading, { &vibratoDepth, &vibratoRate, &vibratoDelay });
    group (outputHeading, { &gain });

    // The text: what to sing, its syllables, Talk It!.
    textPanel = content.toFloat();
    inside = content.reduced (14, 10);
    auto buttons = inside.removeFromRight (170);
    inside.removeFromRight (12);
    textHeading = inside.removeFromTop (20).toFloat();
    helpLabel.setBounds (inside.removeFromBottom (32));
    statusLabel.setBounds (inside.removeFromBottom (22));
    inside.removeFromBottom (4);
    textEditor.setBounds (inside.removeFromTop (juce::jmax (60, inside.getHeight() * 2 / 5)));
    inside.removeFromTop (8);
    lyricsViewport.setBounds (inside);
    layOutLyrics();

    buttons.removeFromTop (24);
    talkButton.setBounds (buttons.removeFromTop (76).withSizeKeepingCentre (160, 72));
    buttons.removeFromTop (10);
    stopButton.setBounds (buttons.removeFromTop (38).withSizeKeepingCentre (140, 36));
}
