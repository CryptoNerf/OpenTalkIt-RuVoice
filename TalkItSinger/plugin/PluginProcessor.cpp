#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <tispeech/capi.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr double engineRate = 11025.0;
constexpr uint32_t languageEnglish = TISPEECH_LANG_ENGLISH;
constexpr uint32_t languageSpanish = TISPEECH_LANG_SPANISH;
constexpr int f0Natural = 0, f0Monotone = 2;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice", 1 }, "Voice",
                                                         TalkItSingerProcessor::voiceNames, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "natural", 1 }, "Natural intonation", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                                                        NormalisableRange<float> (5.0f, 1000.0f, 1.0f, 0.4f), 80.0f,
                                                        AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                                                        NormalisableRange<float> (-24.0f, 6.0f, 0.1f), -6.0f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    return layout;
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
    naturalParameter = parameters.getRawParameterValue ("natural");
    releaseParameter = parameters.getRawParameterValue ("release");
    gainParameter = parameters.getRawParameterValue ("gain");
    // Long enough for a few sentences, so a note rarely reallocates.
    voice.reserve ((size_t) engineRate * 60);
    setText ("La la la, I can sing.", TextMode::English);
}

bool TalkItSingerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void TalkItSingerProcessor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate;
    attackStep = (float) (1.0 / (0.003 * sampleRate));
    sounding = false;
    releasing = false;
    envelope = 0.0f;
    currentNote = -1;
}

void TalkItSingerProcessor::setText (const juce::String& newText, TextMode mode)
{
    text = newText;
    textMode = mode;

    auto next = std::make_shared<Score>();
    if (mode == TextMode::Phonemes)
    {
        // A SoftVoice phoneme string, spoken with the English data, as Russian is.
        next->phonemes = newText.trim().toStdString();
        next->language = languageEnglish;
        status = next->phonemes.empty() ? "No phonemes." : juce::String ("Phonemes as entered.");
    }
    else
    {
        next->language = mode == TextMode::Spanish ? languageSpanish : languageEnglish;
        std::vector<char> out (4096);
        int32_t rc = TISPEECH_OK;
        for (;;)
        {
            rc = tispeech_text_to_phonemes (next->language, newText.toRawUTF8(), out.data(), (int32_t) out.size());
            if (rc != TISPEECH_E_BUFFERFULL || out.size() >= (1u << 20))
                break;
            out.resize (out.size() * 2);
        }
        if (rc == TISPEECH_OK)
        {
            next->phonemes = out.data();
            status = juce::String (next->phonemes);
        }
        else
        {
            status = rc == TISPEECH_E_BADPARAM
                         ? "This text cannot be converted (non Latin-1 letters, or longer than 514 characters)."
                         : "Text conversion failed: error 0x" + juce::String::toHexString (rc);
        }
    }

    const juce::SpinLock::ScopedLockType lock (scoreLock);
    score = next;
}

void TalkItSingerProcessor::startNote (int note)
{
    std::shared_ptr<const Score> current;
    {
        const juce::SpinLock::ScopedTryLockType lock (scoreLock);
        if (! lock.isLocked())
            return; // the text is being replaced right now; skip this note
        current = score;
    }
    if (current == nullptr || current->phonemes.empty())
        return;

    const double hz = juce::jlimit (10.0, 2000.0, juce::MidiMessage::getMidiNoteInHertz (note));
    tispeech_voice_options options { (int32_t) voiceParameter->load(), (int32_t) std::lround (hz), -1, -1,
                                     naturalParameter->load() > 0.5f ? f0Natural : f0Monotone,
                                     -1, -1, -1, -1 };

    uint8_t* samples = nullptr;
    int32_t count = 0, rate = 0;
    // About 0.1 ms per second of speech; see ARCHITECTURE.md, D6.
    if (tispeech_synthesize_ex (current->language, current->phonemes.c_str(), &options,
                                &samples, &count, &rate) != TISPEECH_OK)
        return;

    // The engine pads its last buffer with silence (0x80): trim it.
    int32_t end = count;
    while (end > 0 && std::abs ((int) samples[end - 1] - 0x80) <= 1)
        --end;

    voice.resize ((size_t) end);
    for (int32_t i = 0; i < end; ++i)
        voice[(size_t) i] = (float) ((int) samples[i] - 0x80) / 128.0f;
    tispeech_free_samples (samples);

    step = (rate > 0 ? rate : engineRate) / hostRate;
    readPosition = 0.0;
    currentNote = note;
    sounding = end > 1;
    releasing = false;
    // Every note starts with a 3 ms attack (prepareToPlay's attackStep).
    envelope = 0.0f;
}

void TalkItSingerProcessor::releaseNote()
{
    if (! sounding)
        return;
    releasing = true;
    releaseStep = (float) (1.0 / (std::max (5.0f, releaseParameter->load()) * 0.001 * hostRate));
}

void TalkItSingerProcessor::renderVoice (float* out, int start, int end)
{
    if (! sounding)
        return;
    const auto last = (double) voice.size() - 1.0;
    const double advance = step * pitchBendRatio;
    for (int i = start; i < end; ++i)
    {
        if (readPosition >= last)
        {
            sounding = false;
            return;
        }
        // Linear interpolation: keeps the original's 11 kHz grain (D7, "Lo-fi").
        const auto index = (size_t) readPosition;
        const auto frac = (float) (readPosition - (double) index);
        const float sample = voice[index] + frac * (voice[index + 1] - voice[index]);

        if (releasing)
        {
            envelope -= releaseStep;
            if (envelope <= 0.0f)
            {
                envelope = 0.0f;
                sounding = false;
                return;
            }
        }
        else if (envelope < 1.0f)
        {
            envelope = std::min (1.0f, envelope + attackStep);
        }

        out[i] += sample * envelope;
        readPosition += advance;
    }
}

void TalkItSingerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    auto* out = buffer.getWritePointer (0);
    const int length = buffer.getNumSamples();

    int position = 0;
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const int at = juce::jlimit (0, length, metadata.samplePosition);
        renderVoice (out, position, at);
        position = at;

        if (message.isNoteOn())
            startNote (message.getNoteNumber());
        else if (message.isNoteOff() && message.getNoteNumber() == currentNote)
            releaseNote();
        else if (message.isAllNotesOff() || message.isAllSoundOff())
            releaseNote();
        else if (message.isPitchWheel())
            pitchBendRatio = (float) std::pow (2.0, ((message.getPitchWheelValue() - 8192) / 8192.0) * 2.0 / 12.0);
    }
    renderVoice (out, position, length);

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
             (TextMode) juce::jlimit (0, 2, mode));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TalkItSingerProcessor();
}
