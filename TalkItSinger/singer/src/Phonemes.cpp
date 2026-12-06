#include "singer/Phonemes.h"

#include <algorithm>
#include <array>

namespace singer
{
namespace
{
// The parser's two-character names (TalkIt_OSS data/base_data.c).
constexpr std::array<std::string_view, 45> twoCharacterNames {
    "/H", "/C", "@w", "AA", "AE", "AH", "AO", "AW", "AX", "AY", "CH", "CX", "DH", "DX", "EH", "EY", "ER", "EW",
    "EO", "HH", "IX", "IH", "IM", "IN", "IL", "IY", "IW", "LX", "NX", "OW", "OH", "OY", "OE", "QX", "RX", "R~",
    "SH", "TH", "UH", "UW", "UN", "UM", "UL", "WH", "ZH",
};

// One-character names other than punctuation and digits.
constexpr std::string_view oneCharacterLetters = "BCDFGJKLMNPQRSTVWYZ";

bool contains (const auto& list, std::string_view name)
{
    return std::find (list.begin(), list.end(), name) != list.end();
}

bool isTwoCharacterName (std::string_view pair)
{
    return contains (twoCharacterNames, pair);
}

// The engine offers the second character to the name lookup unless it starts
// an even run of 'H's: that is what makes "SHH" read S + HH.
bool offersSecond (std::string_view word, size_t i)
{
    if (word[i + 1] != 'H')
        return true;
    size_t run = 0;
    for (auto k = i + 1; k < word.size() && word[k] == 'H'; ++k)
        ++run;
    return run % 2 == 1;
}
} // namespace

std::optional<std::vector<Phoneme>> parsePhonemeWord (std::string_view word)
{
    std::vector<Phoneme> phonemes;
    size_t i = 0;
    while (i < word.size())
    {
        const char c = word[i];
        if (c >= '0' && c <= '9')
        {
            if (phonemes.empty() || phonemes.back().stress != 0)
                return std::nullopt;
            phonemes.back().stress = c;
            ++i;
            continue;
        }
        size_t taken = 1;
        if (i + 1 < word.size() && offersSecond (word, i) && isTwoCharacterName (word.substr (i, 2)))
            taken = 2;
        const auto name = word.substr (i, taken);
        if (taken == 1 && oneCharacterLetters.find (c) == std::string_view::npos)
            return std::nullopt;
        phonemes.push_back ({ std::string (name), 0 });
        i += taken;
    }
    return phonemes;
}

std::string writePhonemes (const std::vector<Phoneme>& phonemes)
{
    std::string out;
    for (const auto& p : phonemes)
    {
        out += p.name;
        if (p.stress != 0)
            out += p.stress;
    }
    return out;
}

bool isVowel (std::string_view name)
{
    static constexpr std::array<std::string_view, 28> vowels {
        "IY", "IH", "EH", "AE", "AA", "AH", "AO", "UH", "AX", "IX", "ER", "EY", "AY", "OY",
        "AW", "OW", "UW", "OH", "EW", "EO", "OE", "IW", "UL", "UN", "UM", "IL", "IN", "IM",
    };
    return contains (vowels, name);
}

bool isSonorant (std::string_view name)
{
    static constexpr std::array<std::string_view, 10> sonorants { "R", "RX", "R~", "L", "LX", "M", "N", "NX", "Y", "W" };
    return contains (sonorants, name);
}

bool isGlide (std::string_view name)
{
    return name == "Y" || name == "W";
}

bool isObstruent (std::string_view name)
{
    return ! isVowel (name) && ! isSonorant (name) && name != "WH" && name != "@w";
}

bool isNucleusCode (int code)
{
    // 9..26: vowels; 31..52: diphthongs and the vowels merged with R (AAR 47,
    // OWR 49, UWR 51, ...); 86..89: syllabic L/N; 110..114: EW/EO/OE/IW.
    // 27 and 28 (silence, stop release), 29 and 30 (RX, LX) are not.
    return (code >= 9 && code <= 26) || (code >= 31 && code <= 52) || (code >= 86 && code <= 89)
        || (code >= 110 && code <= 114);
}
} // namespace singer
