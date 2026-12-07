#pragma once

// Phonetics and SoftVoice output (port of TiSpeech.Russian Phonetics/,
// SoftVoice/, Prosody/PhraseClassifier).

#include "Dictionaries.h"
#include "Text.h"

#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace ruvoice
{
enum class RuPhone : uint8_t
{
    A, O, U, E, I, Y, Ah, Schwa, Ih,
    P, Pj, B, Bj, T, Tj, D, Dj, K, Kj, G, Gj, F, Fj, V, Vj, S, Sj, Z, Zj,
    M, Mj, N, Nj, L, Lj, R, Rj, X, Xj,
    Sh, Zh, Ts, Ch, Shch, J,
};

struct PhoneToken
{
    RuPhone phone;
    bool stressed = false;
    int word = 0;
};

/** Converts the words of one phonetic word; each token carries its word's index. */
std::vector<PhoneToken> convertToPhones (const std::vector<StressedWord>& words);

/** The SoftVoice phonemes of one Russian word (English carrier); throws std::runtime_error on a mapping mistake. */
std::string writeWord (const std::vector<PhoneToken>& phones);

/** English phonemes for a Latin word, made safe; nullopt when they are not phoneme words. */
std::optional<std::string> adaptForeign (const std::string& phonemes);

namespace clitics
{
bool isProclitic (u16v word);
bool isUnstressed (u16v word);
bool isEnclitic (u16v word);
bool isHyphenEnclitic (u16v word);
} // namespace clitics

enum class PhraseType { Statement, YesNoQuestion, WhQuestion, Continuation, Open };

/** `boundary`: ".", "!", "?", "," or empty at the end of the text. */
PhraseType classifyPhrase (const std::vector<u16>& sentenceWords, u16v boundary);
/** The punctuation written into the phoneme string, or nullptr. */
const char* softVoiceMark (PhraseType type);
} // namespace ruvoice
