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

    // Phase 3. The voice's sound applies from the next note on (each note renders its syllable).
    const auto ms = AudioParameterFloatAttributes().withLabel ("ms");
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "effort", 2 }, "Vocal effort",
                                                         StringArray { "Normal", "Breathy", "Whispered" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 2 }, "Glottal source",
                                                         StringArray { "Voice's own", "1", "2", "3", "4", "5", "6", "7", "8", "9" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "consonants", 2 }, "Consonants",
                                                         StringArray { "Voice's own", "Slow", "Normal", "Fast", "Very fast" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 2 }, "Attack",
                                                        NormalisableRange<float> (1.0f, 500.0f, 1.0f, 0.4f), 3.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "glide", 2 }, "Glide",
                                                        NormalisableRange<float> (0.0f, 1000.0f, 1.0f, 0.4f), 0.0f, ms));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "bendRange", 2 }, "Bend range", 0, 24, 2,
                                                      AudioParameterIntAttributes().withLabel ("st")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "velocity", 2 }, "Velocity",
                                                        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 60.0f,
                                                        AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibratoDepth", 2 }, "Vibrato depth",
                                                        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
                                                        AudioParameterFloatAttributes().withLabel ("ct")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibratoRate", 2 }, "Vibrato rate",
                                                        NormalisableRange<float> (2.0f, 10.0f, 0.1f), 5.5f,
                                                        AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibratoDelay", 2 }, "Vibrato delay",
                                                        NormalisableRange<float> (0.0f, 2000.0f, 1.0f, 0.5f), 300.0f, ms));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "character", 2 }, "Character",
                                                         StringArray { "Raw", "Lo-fi", "Clean" }, 1));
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
    effortParameter = parameters.getRawParameterValue ("effort");
    sourceParameter = parameters.getRawParameterValue ("source");
    consonantsParameter = parameters.getRawParameterValue ("consonants");
    attackParameter = parameters.getRawParameterValue ("attack");
    glideParameter = parameters.getRawParameterValue ("glide");
    bendRangeParameter = parameters.getRawParameterValue ("bendRange");
    velocityParameter = parameters.getRawParameterValue ("velocity");
    vibratoDepthParameter = parameters.getRawParameterValue ("vibratoDepth");
    vibratoRateParameter = parameters.getRawParameterValue ("vibratoRate");
    vibratoDelayParameter = parameters.getRawParameterValue ("vibratoDelay");
    characterParameter = parameters.getRawParameterValue ("character");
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
    smoothedGain.reset (sampleRate, 0.03);
    smoothedGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainParameter->load()));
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

    // Legato: the new note glides from the one still held.
    const double hz = juce::MidiMessage::getMidiNoteInHertz (note);
    const bool legato = current != nullptr && current->isHeld() && currentNote >= 0;
    const double glideSeconds = legato ? glideParameter->load() * 0.001 : 0.0;
    const double glideFrom = glideSeconds > 0.0 && currentHz > 0.0 ? 12.0 * std::log2 (currentHz / hz) : 0.0;

    // The note before ends: its coda sounds while the new syllable begins.
    if (current != nullptr && current->isActive())
    {
        if (currentIsWholeText)
            current->fadeOut (0.01);
        else
            current->finishQuickly();
    }
    auto* voice = freeVoice();

    auto settings = voiceSettings();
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
        rc = singer::renderSungSyllable (sung->language, sung->lyrics.syllables[(size_t) index].phonemes, settings, hz,
                                         voice->syllable());
    }
    if (rc != TISPEECH_OK)
        return;

    const float sensitivity = velocityParameter->load() * 0.01f;
    singer::Articulation articulation;
    articulation.gain = 1.0f - sensitivity + sensitivity * velocity;
    articulation.hold = ! wholeText;
    articulation.attackSeconds = attackParameter->load() * 0.001;
    articulation.glideSemitones = glideFrom;
    articulation.glideSeconds = glideSeconds;
    voice->start (articulation);
    current = voice;
    currentNote = note;
    currentHz = hz;
    soundingNote.store (note);
    currentIsWholeText = wholeText;
}

singer::VoiceSettings TalkItSingerProcessor::voiceSettings() const
{
    singer::VoiceSettings settings;
    settings.personality = (int) voiceParameter->load();
    settings.voicing = (int) effortParameter->load();
    settings.glottalSource = (int) sourceParameter->load() - 1;
    settings.rate = consonantRates[juce::jlimit (0, 4, (int) consonantsParameter->load())];
    return settings;
}

void TalkItSingerProcessor::talk()
{
    std::shared_ptr<const Score> sung;
    {
        const juce::SpinLock::ScopedTryLockType lock (scoreLock);
        if (! lock.isLocked())
            return;
        sung = score;
    }
    if (sung == nullptr || sung->wholeText.empty())
        return;
    if (current != nullptr && current->isActive())
        current->fadeOut (0.02);
    auto* voice = freeVoice();
    if (singer::renderSyllable (sung->language, sung->wholeText, voiceSettings(), 0.0, false, false, voice->syllable())
        != TISPEECH_OK)
        return;
    voice->start (singer::Articulation { 1.0f, false });
    current = voice;
    currentNote = -1;
    currentIsWholeText = true;
}

void TalkItSingerProcessor::noteOff (int note)
{
    if (note != currentNote || current == nullptr)
        return;
    const double releaseSeconds = std::max (5.0f, releaseParameter->load()) * 0.001;
    if (currentIsWholeText)
        current->fadeOut (releaseSeconds);
    else
        current->release (releaseSeconds); // an open syllable rings out over the release
    currentNote = -1;
    soundingNote.store (-1);
}

void TalkItSingerProcessor::allNotesOff()
{
    for (auto& voice : voices)
        voice.fadeOut (0.05);
    currentNote = -1;
    soundingNote.store (-1);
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
    if (const auto request = talkRequest.exchange (0); request == 1)
        talk();
    else if (request == 2)
        allNotesOff();

    auto* out = buffer.getWritePointer (0);
    const int length = buffer.getNumSamples();
    singer::Expression expression;
    expression.vibratoHz = vibratoRateParameter->load();
    expression.vibratoDelay = vibratoDelayParameter->load() * 0.001;
    expression.interpolation = (singer::Interpolation) juce::jlimit (0, 2, (int) characterParameter->load());
    const auto renderTo = [&] (int from, int to) {
        if (to <= from)
            return;
        expression.bend = std::exp2 (pitchBend * bendRangeParameter->load() / 12.0);
        // The mod wheel adds up to 60 cents of vibrato.
        expression.vibratoCents = vibratoDepthParameter->load() + 60.0 * modWheel;
        for (auto& voice : voices)
            voice.render (out + from, to - from, expression);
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
            pitchBend = (message.getPitchWheelValue() - 8192) / 8192.0;
        else if (message.isControllerOfType (1))
            modWheel = message.getControllerValue() / 127.0;
        else if (message.isResetAllControllers())
            pitchBend = modWheel = 0.0;
    }
    renderTo (position, length);

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (gainParameter->load()));
    const auto gainFrom = smoothedGain.getCurrentValue();
    smoothedGain.skip (length);
    buffer.applyGainRamp (0, 0, length, gainFrom, smoothedGain.getCurrentValue());
    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
        buffer.copyFrom (channel, 0, buffer, 0, 0, length);
}

namespace
{
struct Preset
{
    const char* name;
    std::initializer_list<std::pair<const char*, float>> values; // the rest take their defaults
};

// Voices: 0 Man, 1 Woman, 3 Child, 4 Strong Man, 5 Mellow, 6 Singing Girl, 10 Martian, 11 Big Robot, 13 Old Woman.
const Preset presets[] = {
    { "Init", {} },
    { "Pop Singer", { { "voice", 6 }, { "vibratoDepth", 25 }, { "vibratoDelay", 250 }, { "glide", 60 },
                      { "attack", 10 }, { "release", 250 }, { "character", 2 } } },
    { "Crooner", { { "voice", 5 }, { "vibratoDepth", 30 }, { "vibratoRate", 5 }, { "vibratoDelay", 400 },
                   { "glide", 90 }, { "release", 400 }, { "character", 2 } } },
    { "Choir Boy", { { "voice", 3 }, { "effort", 1 }, { "vibratoDepth", 15 }, { "vibratoDelay", 500 },
                     { "release", 350 }, { "character", 2 } } },
    { "Baritone", { { "voice", 4 }, { "vibratoDepth", 20 }, { "vibratoRate", 5.2f }, { "glide", 40 },
                    { "release", 200 }, { "character", 2 } } },
    { "Whisper", { { "voice", 1 }, { "effort", 2 }, { "release", 300 }, { "attack", 20 } } },
    { "Robot", { { "voice", 11 }, { "character", 0 }, { "release", 30 }, { "consonants", 3 } } },
    { "Martian", { { "voice", 10 }, { "vibratoDepth", 60 }, { "vibratoRate", 7.5f }, { "vibratoDelay", 0 },
                   { "glide", 120 } } },
    { "Grandma", { { "voice", 13 }, { "vibratoDepth", 45 }, { "vibratoRate", 6.5f }, { "vibratoDelay", 100 } } },
    { "Retro Lo-fi", { { "voice", 0 }, { "character", 0 }, { "velocity", 0 } } },
};
} // namespace

int TalkItSingerProcessor::getNumPrograms()
{
    return (int) std::size (presets);
}

const juce::String TalkItSingerProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String (presets[index].name) : juce::String();
}

void TalkItSingerProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;
    program = index;
    for (auto* p : getParameters())
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (parameter == nullptr || parameter->getParameterID() == "play") // how notes sing is not a sound
            continue;
        auto value = parameter->getDefaultValue();
        for (const auto& [id, v] : presets[index].values)
            if (parameter->getParameterID() == id)
                value = parameter->convertTo0to1 (v);
        parameter->setValueNotifyingHost (value);
    }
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
    state.setProperty ("program", program, nullptr);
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
    program = juce::jlimit (0, getNumPrograms() - 1, (int) state.getProperty ("program", 0));
    const auto mode = (int) state.getProperty ("textMode", 0);
    setText (state.getProperty ("text", "").toString(),
             (TextMode) juce::jlimit (0, textModeCount - 1, mode));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TalkItSingerProcessor();
}
