#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "singer/Lyrics.h"
#include "singer/Voice.h"

#include <array>
#include <atomic>
#include <memory>
#include <string>

/**
 * TalkIt Singer (docs/ARCHITECTURE.md). Every MIDI note sings the next
 * syllable of the lyrics at the note's pitch, its vowel held while the note is
 * down; "Whole text" mode keeps phase 0's behaviour (each note speaks all of
 * it). Monophonic, last note wins. The text is Russian (ruvoice, the C++ port
 * of TiSpeech.Russian, sung with the English data), English or Spanish (the
 * engine's own front ends), or SoftVoice phonemes.
 */
class TalkItSingerProcessor final : public juce::AudioProcessor
{
public:
    /** Saved in the state by number: add new ones at the end. */
    enum class TextMode { English = 0, Spanish = 1, Phonemes = 2, Russian = 3 };
    static constexpr int textModeCount = 4;
    enum class PlayMode { Syllables = 0, WholeText = 1 };

    /** What the notes sing: the lyrics, and the whole text for "Whole text" mode. */
    struct Score
    {
        singer::Lyrics lyrics;
        std::string wholeText;
        uint32_t language = 1;
    };

    /** MIDI notes 0..11 (C-2..B-2 in Ableton, C0..B0 in FL Studio) jump to lines 1..12. */
    static constexpr int keyswitchCount = 12;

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
    /** What the last setText produced: the syllable count, or why there are none. */
    juce::String getStatus() const { return status; }
    /** Message thread: the lyrics as last set. */
    std::shared_ptr<const Score> getScore() const { return messageScore; }

    /** The syllable the next note sings. */
    int getCursor() const { return cursor.load(); }
    /** Any thread: the next note sings syllable `index`. */
    void requestCursor (int index) { requestedCursor.store (index); }

    juce::AudioProcessorValueTreeState parameters;

    static const juce::StringArray voiceNames;

private:
    void noteOn (int note, float velocity);
    void noteOff (int note);
    void allNotesOff();
    singer::Voice* freeVoice();

    // Message thread.
    juce::String text;
    TextMode textMode = TextMode::Russian;
    juce::String status;
    std::shared_ptr<const Score> messageScore;

    // Shared: replaced by the message thread, read by the audio thread.
    juce::SpinLock scoreLock;
    std::shared_ptr<const Score> score;
    std::atomic<int> cursor { 0 };
    std::atomic<int> requestedCursor { -1 };

    // Audio thread.
    std::array<singer::Voice, 4> voices;
    singer::Voice* current = nullptr;
    int currentNote = -1;
    bool currentIsWholeText = false;
    double hostRate = 44100.0;
    double pitchBend = 1.0;
    bool wasPlaying = false;
    double lastPpq = 0.0;

    std::atomic<float>* voiceParameter = nullptr;
    std::atomic<float>* playParameter = nullptr;
    std::atomic<float>* naturalParameter = nullptr;
    std::atomic<float>* releaseParameter = nullptr;
    std::atomic<float>* gainParameter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkItSingerProcessor)
};
