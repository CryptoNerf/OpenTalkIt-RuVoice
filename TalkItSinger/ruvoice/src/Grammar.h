#pragma once

// Grammar (port of TiSpeech.Russian/Grammar: Prepositions, Numerals, NumberReader).

#include "Dictionaries.h"
#include "Text.h"

#include <optional>
#include <vector>

namespace ruvoice
{
/** The cases a preposition governs, most likely first; empty when it is none. */
const std::vector<Case>* governs (u16v word);

enum class Plurality { One, Few, Many };

namespace numerals
{
Plurality pluralityOf (long long n);
std::vector<u16> cardinal (long long n, Case c = Case::Nominative, Gender gender = Gender::Masculine, bool animate = false);
/** `gender` nullopt means plural. */
std::vector<u16> ordinal (long long n, Case c = Case::Nominative, std::optional<Gender> gender = Gender::Masculine,
                          bool animate = false);
} // namespace numerals

/** Replaces number tokens, with what belongs to them, by the Word tokens that say them. */
std::vector<Token> expandNumbers (u16v text, const std::vector<Token>& tokens, const NounLexicon* nouns);
} // namespace ruvoice
