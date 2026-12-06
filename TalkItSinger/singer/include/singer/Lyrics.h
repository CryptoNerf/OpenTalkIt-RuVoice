#pragma once

// Lyrics: phoneme lines (a language front end's output) split into the
// syllables the notes sing, one per note. See docs/ARCHITECTURE.md, D4.

#include "singer/Phonemes.h"

#include <string>
#include <string_view>
#include <vector>

namespace singer
{
/** Where consonants between two vowels go. */
enum class SyllableRules
{
    /** Open syllables: every consonant starts the next syllable, except a
        sonorant before another consonant ("кар-та", "пол-ка", "най-ти").
        A consonant before Y stays with it ("до-ля"). For Russian. */
    Russian,
    /** The longest English onset starts the next syllable ("twin-kle", "lit-tle", "won-der"). */
    English,
    /** The longest Spanish onset: one consonant, or a stop or F before L or R ("pro-ble-ma", "cons-truir"). */
    Spanish,
};

struct Syllable
{
    std::vector<Phoneme> onset;
    Phoneme nucleus;             // empty name when the syllable has no vowel
    std::vector<Phoneme> coda;
    std::string phonemes;        // what the engine renders: onset, nucleus, coda as one word
    std::string display;         // for the editor: lower case, no stress digits
    int line = 0;
    bool startsWord = false;
};

struct Lyrics
{
    std::vector<Syllable> syllables;
    std::vector<int> lineStarts; // first syllable of each line that has any
    std::vector<std::string> problems; // words that could not be read

    bool empty() const { return syllables.empty(); }
};

/** Splits one word's phonemes into syllables (nuclei: isVowel). */
std::vector<Syllable> syllabifyWord (const std::vector<Phoneme>& word, SyllableRules rules);

/**
 * Splits phoneme lines into syllables. Punctuation separates words; a word
 * without a vowel (Russian "в", "с", "к") joins the next word, or the one
 * before it at the end of a line.
 */
Lyrics buildLyrics (const std::vector<std::string>& phonemeLines, SyllableRules rules);
} // namespace singer
