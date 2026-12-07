#include "singer/RussianText.h"

#include "Utf8.h"

#include <tispeech/capi.h>

#include <vector>

namespace singer
{

ruvoice::LatinPhonemizer nativeEnglishPhonemizer()
{
    return [] (const std::string& word) -> std::optional<std::string> {
        if ((tispeech_languages() & TISPEECH_LANG_ENGLISH) == 0)
            return std::nullopt;
        std::u32string chars;
        if (! utf8::decode (word, chars) || word.find ('\0') != std::string::npos)
            return std::nullopt;
        size_t utf16 = 0;
        bool blank = true;
        for (auto c : chars)
        {
            if (c > 0xFF)
                return std::nullopt; // the rule tables are 8-bit
            utf16 += 1; // Latin-1: one UTF-16 unit each
            if (! (c == ' ' || (c >= 0x09 && c <= 0x0D) || c == 0x85 || c == 0xA0))
                blank = false;
        }
        if (utf16 > 514)
            return std::nullopt;
        if (blank)
            return std::string();

        int32_t size = (int32_t) std::max<size_t> (512, word.size() * 8 + 64);
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            std::vector<char> out ((size_t) size);
            const auto rc = tispeech_text_to_phonemes (TISPEECH_LANG_ENGLISH, word.c_str(), out.data(), size);
            if (rc == TISPEECH_OK)
                return std::string (out.data());
            if (rc != TISPEECH_E_BUFFERFULL)
                return std::nullopt;
            size *= 4;
        }
        return std::nullopt;
    };
}
} // namespace singer

namespace singer
{
const ruvoice::FrontEnd& russianFrontEnd()
{
    static const ruvoice::FrontEnd frontEnd (nativeEnglishPhonemizer());
    return frontEnd;
}

RussianText readRussian (const std::vector<std::string>& lines)
{
    RussianText out;
    const auto& frontEnd = russianFrontEnd();
    for (const auto& line : lines)
    {
        try
        {
            const auto analysis = frontEnd.analyze (line);
            std::vector<LyricWord> words;
            for (const auto& phrase : analysis.phrases)
                for (const auto& word : phrase.words)
                    if (! word.phonemes.empty())
                        words.push_back ({ word.phonemes, word.latin ? std::string() : word.spelling });
            auto phonemes = analysis.phonemes();
            if (! phonemes.empty() && phonemes.front() == ' ')
                phonemes.erase (0, 1);
            if (! phonemes.empty())
                out.phonemeLines.push_back (std::move (phonemes));
            out.lines.push_back (std::move (words));
            out.warnings.insert (out.warnings.end(), analysis.warnings.begin(), analysis.warnings.end());
        }
        catch (const std::exception& e)
        {
            out.problems.push_back (line.substr (0, 60) + ": " + e.what());
        }
    }
    return out;
}
} // namespace singer
