#pragma once

// SoftVoice phoneme names: reading a phoneme word the way the engine's parser
// does (a port of TiSpeech.Russian/SoftVoice/SoftVoiceInventory.cs), and the
// classes the syllable splitter needs.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace singer
{
/** One phoneme of a word, with the stress digit that followed it, if any. */
struct Phoneme
{
    std::string name;
    char stress = 0; // '1'..'9' after a vowel, or 0

    bool operator== (const Phoneme&) const = default;
};

/**
 * Splits one phoneme word (no spaces, no punctuation) into names the way the
 * engine does: two characters when the pair is a name, "SHH" as S + HH.
 * Stress digits attach to the phoneme before them. Returns nothing when part
 * of the word is not a phoneme name.
 */
std::optional<std::vector<Phoneme>> parsePhonemeWord (std::string_view word);

/** Writes phonemes back as one word: names and stress digits, no spaces. */
std::string writePhonemes (const std::vector<Phoneme>& phonemes);

/** A syllable nucleus: a vowel, a diphthong, or a syllabic UL/UN/UM/IL/IN/IM. */
bool isVowel (std::string_view name);

/** R, L, M, N and the glides: the consonants that may close a syllable before another. */
bool isSonorant (std::string_view name);

/** Y and W: they may follow any consonant at the start of a syllable (palatalisation). */
bool isGlide (std::string_view name);

/** The stop and fricative consonants. */
bool isObstruent (std::string_view name);

/**
 * True for an event code (tispeech_event.value of a TISPEECH_EVENT_PHONEME)
 * that is a nucleus: a vowel, a diphthong, a vowel the engine merged with a
 * following R, or a syllabic consonant. Measured on TalkIt_OSS; see
 * docs/ARCHITECTURE.md, D5.
 */
bool isNucleusCode (int code);
} // namespace singer
