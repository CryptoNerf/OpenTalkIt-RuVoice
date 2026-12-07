#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "singer/RussianText.h"
#include "singer/SyllableRenderer.h"

#include <tispeech/capi.h>

#include <algorithm>
#include <cmath>

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice", 1 }, "Voice",
                                                         TalkItSingerProcessor::voiceNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "play", 1 }, "Each note sings",
                                                         StringArray { "Next syllable", "Whole text" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "natural", 1 }, "Natural intonation", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                                                        NormalisableRange<float> (5.0f, 1000.0f, 1.0f, 0.4f), 80.0f,
                                                        AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                                                        NormalisableRange<float> (-24.0f, 6.0f, 0.1f), -6.0f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    return layout;
}

/** The front end's phonemes for one line of text, or the error code. */
int32_t textToPhonemes (uint32_t language, const juce::String& line, std::string& out)
{
    std::vector<char> buffer (4096);
    int32_t rc = TISPEECH_OK;
    for (;;)
    {
        rc = tispeech_text_to_phonemes (language, line.toRawUTF8(), buffer.data(), (int32_t) buffer.size());
        if (rc != TISPEECH_E_BUFFERFULL || buffer.size() >= (1u << 20))
            break;
        buffer.resize (buffer.size() * 2);
    }
    if (rc == TISPEECH_OK)
        out = buffer.data();
    return rc;
}
/** The front end's warnings, short: guessed stress and homographs are where a '+' may be wanted. */
juce::String russianNotes (const std::vector<std::string>& warnings)
{
    const auto collect = [&] (const char* prefix) {
        juce::StringArray words;
        const auto p = juce::String::fromUTF8 (prefix);
        for (const auto& w : warnings)
        {
            const auto warning = juce::String::fromUTF8 (w.c_str());
            if (warning.startsWith (p))
                words.addIfNotAlreadyThere (warning.fromFirstOccurrenceOf (p, false, false).upToFirstOccurrenceOf (" (", false, false));
        }
        if (words.size() > 6)
        {
            const auto more = words.size() - 6;
            words.removeRange (6, more);
            words.add (juce::String::fromUTF8 ("ещё ") + juce::String (more));
        }
        return words.joinIntoString (", ");
    };
    juce::StringArray parts;
    if (const auto guessed = collect ("Ударение угадано: "); guessed.isNotEmpty())
        parts.add (juce::String::fromUTF8 ("Ударение угадано: ") + guessed + ".");
    if (const auto homographs = collect ("Омограф: "); homographs.isNotEmpty())
        parts.add (juce::String::fromUTF8 ("Омографы: ") + homographs + ".");
    if (const auto latin = collect ("Латиница пропущена: "); latin.isNotEmpty())
        parts.add (juce::String::fromUTF8 ("Латиница пропущена: ") + latin + ".");
    return parts.joinIntoString (" ");
}
} // namespace

const juce::StringArray TalkItSingerProcessor::voiceNames {
    "Man", "Woman", "Hyper Female", "Child", "Strong Man", "Mellow", "Singing Girl", "Strong Woman",
    "Fly", "Little Robot", "Martian", "Big Robot", "Hyper Male", "Old Woman", "Little Man",
    "Imaginary Man", "Nerd", "Whiner", "Wobbly", "Singing Boy"
};

TalkItSingerProcessor::TalkItSingerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "TalkItSinger", createLayout())
{
    voiceParameter = parameters.getRawParameterValue ("voice");
    playParameter = parameters.getRawParameterValue ("play");
    naturalParameter = parameters.getRawParameterValue ("natural");
    releaseParameter = parameters.getRawParameterValue ("release");
    gainParameter = parameters.getRawParameterValue ("gain");
    for (auto& voice : voices)
        voice.prepare (hostRate, 30.0);
    setText (juce::String::fromUTF8 ("В лесу родилась ёлочка,\nВ лесу она росла."), TextMode::Russian);
}

bool TalkItSingerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void TalkItSingerProcessor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate;
    // Room for a syllable, or about 30 s of "Whole text", without allocating
    // on the audio thread.
    for (auto& voice : voices)
        voice.prepare (hostRate, 30.0);
    current = nullptr;
    currentNote = -1;
    wasPlaying = false;
}

void TalkItSingerProcessor::setText (const juce::String& newText, TextMode mode)
{
    text = newText;
    textMode = mode;

    auto next = std::make_shared<Score>();
    next->language = mode == TextMode::Spanish ? TISPEECH_LANG_SPANISH : TISPEECH_LANG_ENGLISH;
    std::vector<std::string> lines;
    juce::StringArray problems;
    juce::String notes;
    if (mode == TextMode::Russian)
    {
        std::vector<std::string> textLines;
        for (const auto& raw : juce::StringArray::fromLines (newText))
            if (const auto line = raw.trim(); line.isNotEmpty())
                textLines.push_back (line.toStdString());
        auto russian = singer::readRussian (textLines);
        next->lyrics = singer::buildLyrics (russian.lines, singer::SyllableRules::Russian);
        lines = std::move (russian.phonemeLines);
        for (const auto& problem : russian.problems)
            problems.add (juce::String::fromUTF8 (problem.c_str()));
        notes = russianNotes (russian.warnings);
    }
    for (const auto& raw : juce::StringArray::fromLines (mode == TextMode::Russian ? juce::String() : newText))
    {
        const auto line = raw.trim();
        if (line.isEmpty())
            continue;
        if (mode == TextMode::Phonemes)
        {
            // SoftVoice phonemes, spoken with the English data, as Russian is.
            lines.push_back (line.toUpperCase().replace ("@W", "@w").toStdString());
            continue;
        }
        std::string phonemes;
        const auto rc = textToPhonemes (next->language, line, phonemes);
        if (rc == TISPEECH_OK)
            lines.push_back (phonemes);
        else
            problems.add ("\"" + line.substring (0, 30) + "\": "
                          + (rc == TISPEECH_E_BADPARAM ? juce::String ("cannot be read (a line is at most 514 characters)")
                                                       : "error 0x" + juce::String::toHexString (rc)));
    }

    const auto rules = mode == TextMode::English   ? singer::SyllableRules::English
                     : mode == TextMode::Spanish   ? singer::SyllableRules::Spanish
                                                   : singer::SyllableRules::Russian;
    if (mode != TextMode::Russian)
        next->lyrics = singer::buildLyrics (lines, rules);
    for (const auto& line : lines)
        next->wholeText += (next->wholeText.empty() ? "" : " ") + line;
    for (const auto& word : next->lyrics.problems)
        problems.add ("not phonemes: " + juce::String::fromUTF8 (word.c_str()));

    const auto syllables = (int) next->lyrics.syllables.size();
    const auto lineCount = (int) next->lyrics.lineStarts.size();
    status = syllables == 0 ? juce::String ("No syllables.")
                            : juce::String (syllables) + (syllables == 1 ? " syllable" : " syllables") + " in "
                                  + juce::String (lineCount) + (lineCount == 1 ? " line." : " lines.");
    if (! problems.isEmpty())
        status += " " + problems.joinIntoString ("; ");
    if (notes.isNotEmpty())
        status += " " + notes;

    messageScore = next;
    {
        const juce::SpinLock::ScopedLockType lock (scoreLock);
        score = std::move (next);
    }
    requestCursor (0);
}

singer::Voice* TalkItSingerProcessor::freeVoice()
{
    for (auto& voice : voices)
        if (! voice.isActive())
            return &voice;
    // All busy (fast notes with long tails): take one that is not the current.
    for (auto& voice : voices)
        if (&voice != current)
        {
            voice.stopNow();
            return &voice;
        }
    return &voices[0];
}

void TalkItSingerProcessor::noteOn (int note, float velocity)
{
    std::shared_ptr<const Score> sung;
    {
        const juce::SpinLock::ScopedTryLockType lock (scoreLock);
        if (! lock.isLocked())
            return; // the text is being replaced right now; skip this note
        sung = score;
    }
    if (sung == nullptr)
        return;

    if (note < keyswitchCount)
    {
        if (note < (int) sung->lyrics.lineStarts.size())
            cursor.store (sung->lyrics.lineStarts[(size_t) note]);
        return;
    }

    const bool wholeText = (int) playParameter->load() == (int) PlayMode::WholeText;
    if (wholeText ? sung->wholeText.empty() : sung->lyrics.empty())
        return;

    // The note before ends: its coda sounds while the new syllable begins.
    if (current != nullptr && current->isActive())
    {
        if (currentIsWholeText)
            current->fadeOut (0.01);
        else
            current->finishQuickly();
    }
    auto* voice = freeVoice();

    singer::VoiceSettings settings;
    settings.personality = (int) voiceParameter->load();
    const double hz = juce::MidiMessage::getMidiNoteInHertz (note);
    int32_t rc = TISPEECH_OK;
    // About 0.1 ms per syllable; see ARCHITECTURE.md, D6.
    if (wholeText)
    {
        rc = singer::renderSyllable (sung->language, sung->wholeText, settings, hz,
                                     naturalParameter->load() < 0.5f, false, voice->syllable());
    }
    else
    {
        const auto count = (int) sung->lyrics.syllables.size();
        auto index = cursor.load();
        if (index < 0 || index >= count)
            index = 0;
        cursor.store ((index + 1) % count);
        // A held vowel is steadiest without the voice's pitch jitter.
        settings.f0Perturb = 0;
        rc = singer::renderSyllable (sung->language, sung->lyrics.syllables[(size_t) index].phonemes, settings, hz,
                                     true, true, voice->syllable());
    }
    if (rc != TISPEECH_OK)
        return;

    voice->start (0.4f + 0.6f * velocity, ! wholeText);
    current = voice;
    currentNote = note;
    currentIsWholeText = wholeText;
}

void TalkItSingerProcessor::noteOff (int note)
{
    if (note != currentNote || current == nullptr)
        return;
    if (currentIsWholeText)
        current->fadeOut (std::max (5.0f, releaseParameter->load()) * 0.001);
    else
        current->release();
    currentNote = -1;
}

void TalkItSingerProcessor::allNotesOff()
{
    for (auto& voice : voices)
        voice.fadeOut (0.05);
    currentNote = -1;
}

void TalkItSingerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // The lyrics start again when playback starts or jumps back (a loop).
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            const bool playing = position->getIsPlaying();
            const auto ppq = position->getPpqPosition();
            bool restart = playing && ! wasPlaying;
            if (playing && wasPlaying && ppq.hasValue() && *ppq < lastPpq - 0.01)
                restart = true;
            if (ppq.hasValue())
                lastPpq = *ppq;
            wasPlaying = playing;
            if (restart)
                cursor.store (0);
        }
    if (const auto requested = requestedCursor.exchange (-1); requested >= 0)
        cursor.store (requested);

    auto* out = buffer.getWritePointer (0);
    const int length = buffer.getNumSamples();
    const auto renderTo = [&] (int from, int to) {
        if (to > from)
            for (auto& voice : voices)
                voice.render (out + from, to - from, pitchBend);
    };

    int position = 0;
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const int at = juce::jlimit (0, length, metadata.samplePosition);
        renderTo (position, at);
        position = at;

        if (message.isNoteOn())
            noteOn (message.getNoteNumber(), message.getFloatVelocity());
        else if (message.isNoteOff())
            noteOff (message.getNoteNumber());
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            allNotesOff();
        else if (message.isPitchWheel())
            pitchBend = std::pow (2.0, ((message.getPitchWheelValue() - 8192) / 8192.0) * 2.0 / 12.0);
    }
    renderTo (position, length);

    buffer.applyGain (0, 0, length, juce::Decibels::decibelsToGain (gainParameter->load()));
    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
        buffer.copyFrom (channel, 0, buffer, 0, 0, length);
}

juce::AudioProcessorEditor* TalkItSingerProcessor::createEditor()
{
    return new TalkItSingerEditor (*this);
}

void TalkItSingerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty ("text", text, nullptr);
    state.setProperty ("textMode", (int) textMode, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TalkItSingerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    parameters.replaceState (state);
    const auto mode = (int) state.getProperty ("textMode", 0);
    setText (state.getProperty ("text", "").toString(),
             (TextMode) juce::jlimit (0, textModeCount - 1, mode));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TalkItSingerProcessor();
}
