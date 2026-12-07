#pragma once

// Russian lyrics: ruvoice's front end joined to the engine (Latin words go
// through the native English front end, as RussianFrontEnd.CreateDefault does)
// and to the lyrics (the words keep their spelling, so syllables show letters).

#include "singer/Lyrics.h"

#include <ruvoice/FrontEnd.h>

#include <string>
#include <vector>

namespace singer
{
/** English phonemes for a Latin word through tispeech_text_to_phonemes, with TiSpeechNative.TextToPhonemes' checks. */
ruvoice::LatinPhonemizer nativeEnglishPhonemizer();

/** The front end with the native English phonemizer, made on first use (a few ms); thread-safe. */
const ruvoice::FrontEnd& russianFrontEnd();

struct RussianText
{
    std::vector<std::vector<LyricWord>> lines; // for buildLyrics
    std::vector<std::string> phonemeLines;     // the English-carrier phonemes of each line that says anything
    std::vector<std::string> warnings;         // the front end's, in Russian
    std::vector<std::string> problems;         // lines that could not be read
};

/** Reads lines of Russian text (UTF-8). Sing the result with the English data (TISPEECH_LANG_ENGLISH). */
RussianText readRussian (const std::vector<std::string>& lines);
} // namespace singer
