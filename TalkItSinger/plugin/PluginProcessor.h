#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <string>
#include <vector>

/**
 * Phase 0 prototype (docs/ARCHITECTURE.md, section 9): every MIDI note sings
 * the whole text at the note's pitch, monophonic, last note wins. The text is
 * English or Spanish (the engine's own front ends) or a SoftVoice phoneme
 * string, which is how Russian can be tried before the C++ port: paste the
 * "phonemes:" line rusay prints.
 */
class TalkItSingerProcessor final : public juce::AudioProcessor
{
public:
    enum class TextMode { English = 0, Spanish = 1, Phonemes = 2 };

    TalkItSingerProcessor();
    ~TalkItSingerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Message thread: converts the text and hands it to the audio thread. */
    void setText (const juce::String& text, TextMode mode);
    juce::String getText() const { return text; }
    TextMode getTextMode() const { return textMode; }
    /** What the last setText produced: the phonemes, or why there are none. */
    juce::String getStatus() const { return status; }

    juce::AudioProcessorValueTreeState parameters;

    static const juce::StringArray voiceNames;

private:
    /** What a note sings: the phonemes and the engine language to speak them in. */
    struct Score
    {
        std::string phonemes;
        uint32_t language = 1;
    };

    void startNote (int note);
    void releaseNote();
    void renderVoice (float* out, int start, int end);

    // Message thread.
    juce::String text;
    TextMode textMode = TextMode::English;
    juce::String status;

    // Shared: replaced by the message thread, read by the audio thread.
    juce::SpinLock scoreLock;
    std::shared_ptr<const Score> score;

    // Audio thread: one voice.
    std::vector<float> voice;      // engine output, 11025 Hz, -1..1
    double readPosition = 0.0;
    double step = 0.0;             // engine samples per output sample
    double hostRate = 44100.0;
    int currentNote = -1;
    bool sounding = false;
    bool releasing = false;
    float envelope = 0.0f;
    float attackStep = 0.0f;
    float releaseStep = 0.0f;
    float pitchBendRatio = 1.0f;

    std::atomic<float>* voiceParameter = nullptr;
    std::atomic<float>* naturalParameter = nullptr;
    std::atomic<float>* releaseParameter = nullptr;
    std::atomic<float>* gainParameter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkItSingerProcessor)
};
