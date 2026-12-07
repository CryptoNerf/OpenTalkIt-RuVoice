#pragma once

// ruvoice: Russian text to SoftVoice phonemes, a C++ port of TiSpeech.Russian
// (RussianFrontEnd.CreateDefault(): the English carrier, the seed lexicon, the
// full form dictionary, nouns, homographs, the suffix stress model). Its output
// matches the C# front end's byte for byte (tests/RuVoiceParity.cpp).
//
// Text in and out is UTF-8. Thread-safe once constructed.

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ruvoice
{
struct Word
{
    int start = 0;           // UTF-16 index in the text, as the C# front end counts
    int length = 0;
    std::string spelling;    // lower case, '+' before the stressed vowel, or the Latin word as written
    std::string phonemes;    // SoftVoice phonemes, "" when the word says nothing
    bool latin = false;
};

struct Phrase
{
    std::vector<Word> words;
    const char* mark = nullptr; // ".", "?", "," or nullptr: what ends the phrase in the phoneme string
};

struct Analysis
{
    std::vector<Phrase> phrases;
    std::vector<std::string> warnings; // in Russian: guessed stress, homographs, skipped Latin words

    /** The SoftVoice phoneme string, optionally with "@w" word marks. */
    std::string phonemes (bool wordMarks = false) const;
    /** The text as read: "прив+ет, как дел+а". */
    std::string stressedText() const;
};

/** English SoftVoice phonemes for a Latin word, or nullopt when unavailable. */
using LatinPhonemizer = std::function<std::optional<std::string> (const std::string& word)>;

class FrontEnd
{
public:
    /** Loads the bundled dictionaries (about 0.1 s): do it off the audio thread. */
    explicit FrontEnd (LatinPhonemizer latin = {});
    ~FrontEnd();

    /** Throws std::runtime_error when the text cannot be written as phonemes (TextToPhonemes' BadParam). */
    Analysis analyze (const std::string& utf8Text) const;

    /** analyze(text).phonemes(wordMarks), or nullopt where the C# front end reports a failure. */
    std::optional<std::string> textToPhonemes (const std::string& utf8Text, bool wordMarks = false) const;

    /** Why a bundled dictionary could not be loaded; empty when all loaded. */
    const std::vector<std::string>& loadErrors() const;

    struct Data; // defined in FrontEnd.cpp

private:
    std::unique_ptr<Data> data;
    LatinPhonemizer latin;
};
} // namespace ruvoice
