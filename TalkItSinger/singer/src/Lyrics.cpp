#include "singer/Lyrics.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace singer
{
namespace
{
bool in (std::string_view name, std::initializer_list<std::string_view> names)
{
    return std::find (names.begin(), names.end(), name) != names.end();
}

bool isLegalOnset (const std::vector<Phoneme>& onset, size_t from, SyllableRules rules)
{
    const auto size = onset.size() - from;
    if (size == 0)
        return true;
    const auto at = [&] (size_t i) -> std::string_view { return onset[from + i].name; };

    // A glide may follow any onset: "music" M+Y, "queen" K+W, "до-ля" L+Y.
    if (size >= 2 && isGlide (at (size - 1)))
    {
        std::vector<Phoneme> head (onset.begin() + (long) from, onset.end() - 1);
        return isLegalOnset (head, 0, rules);
    }

    if (size == 1)
        return at (0) != "NX";

    if (rules == SyllableRules::Spanish)
        return size == 2 && in (at (0), { "P", "B", "F", "K", "G", "T", "D" }) && in (at (1), { "L", "R" })
            && ! (at (0) == "D" && at (1) == "L");

    // English.
    if (size == 2)
    {
        const auto a = at (0), b = at (1);
        if (a == "S")
            return in (b, { "P", "T", "K", "M", "N", "L", "F" });
        if (b == "L")
            return in (a, { "P", "B", "K", "G", "F", "SH" });
        if (b == "R")
            return in (a, { "P", "B", "T", "D", "K", "G", "F", "TH", "SH" });
        return false;
    }
    if (size == 3)
        return at (0) == "S" && in (at (1), { "P", "T", "K" }) && in (at (2), { "R", "L" })
            && ! (at (1) == "T" && at (2) == "L");
    return false;
}

/** Where the onset of the next syllable starts within the consonants between two vowels. */
size_t onsetStart (const std::vector<Phoneme>& cluster, SyllableRules rules)
{
    if (cluster.size() < 2)
        return 0;
    if (rules == SyllableRules::Russian)
        return isSonorant (cluster[0].name) && ! isGlide (cluster[1].name) ? 1 : 0;
    for (size_t s = 0; s < cluster.size(); ++s)
        if (isLegalOnset (cluster, s, rules))
            return s;
    return cluster.size() - 1;
}

std::string lower (std::string_view s)
{
    std::string out;
    for (const char c : s)
        if (! (c >= '0' && c <= '9'))
            out += (char) std::tolower ((unsigned char) c);
    return out;
}

/** Fills phonemes and display from onset, nucleus and coda. */
void finish (Syllable& s)
{
    std::vector<Phoneme> all;
    // At the start of a syllable LX and RX are the plain consonants; a lone
    // syllabic liquid can crash the engine (TalkIt_OSS, see the RuVoice notes).
    for (auto p : s.onset)
    {
        if (p.name == "LX") p.name = "L";
        if (p.name == "RX") p.name = "R";
        all.push_back (p);
    }
    if (! s.nucleus.name.empty())
        all.push_back (s.nucleus);
    for (auto p : s.coda)
    {
        // A vowel + R is one merged phoneme to the engine (AA R -> "AAR"), which
        // has no steady vowel to hold. RX keeps them apart: "aa...r".
        if (p.name == "R" && ! s.nucleus.name.empty())
            p.name = "RX";
        all.push_back (p);
    }

    s.phonemes = writePhonemes (all);
    // Written as one word, the names must read back the same; otherwise keep
    // the parts apart (the engine reads "S" + "HH" as S HH, "D" + "H..." not).
    if (const auto back = parsePhonemeWord (s.phonemes); ! back || *back != all)
    {
        s.phonemes.clear();
        for (const auto& p : all)
        {
            if (! s.phonemes.empty())
                s.phonemes += ' ';
            s.phonemes += writePhonemes ({ p });
        }
    }

    s.display.clear();
    for (const auto& p : all)
        s.display += lower (p.name);
}
} // namespace

std::vector<Syllable> syllabifyWord (const std::vector<Phoneme>& word, SyllableRules rules)
{
    std::vector<size_t> nuclei;
    for (size_t i = 0; i < word.size(); ++i)
        if (isVowel (word[i].name))
            nuclei.push_back (i);

    std::vector<Syllable> out;
    if (nuclei.empty())
    {
        Syllable s;
        s.onset = word;
        s.startsWord = true;
        finish (s);
        out.push_back (std::move (s));
        return out;
    }

    out.resize (nuclei.size());
    out[0].onset.assign (word.begin(), word.begin() + (long) nuclei[0]);
    out[0].startsWord = true;
    for (size_t k = 0; k < nuclei.size(); ++k)
    {
        out[k].nucleus = word[nuclei[k]];
        const auto clusterBegin = nuclei[k] + 1;
        const auto clusterEnd = k + 1 < nuclei.size() ? nuclei[k + 1] : word.size();
        std::vector<Phoneme> cluster (word.begin() + (long) clusterBegin, word.begin() + (long) clusterEnd);
        if (k + 1 == nuclei.size())
        {
            out[k].coda = std::move (cluster);
            break;
        }
        const auto split = onsetStart (cluster, rules);
        out[k].coda.assign (cluster.begin(), cluster.begin() + (long) split);
        out[k + 1].onset.assign (cluster.begin() + (long) split, cluster.end());
    }
    for (auto& s : out)
        finish (s);
    return out;
}

Lyrics buildLyrics (const std::vector<std::string>& phonemeLines, SyllableRules rules)
{
    Lyrics lyrics;
    int lineNumber = 0;
    for (const auto& line : phonemeLines)
    {
        // Words: runs of name characters. Punctuation and spaces separate them.
        std::vector<std::vector<Phoneme>> words;
        std::string current;
        const auto flush = [&] {
            if (current.empty())
                return;
            if (auto parsed = parsePhonemeWord (current))
            {
                std::erase_if (*parsed, [] (const Phoneme& p) { return p.name == "@w"; });
                if (! parsed->empty())
                    words.push_back (std::move (*parsed));
            }
            else
            {
                lyrics.problems.push_back (current);
            }
            current.clear();
        };
        for (size_t i = 0; i < line.size(); ++i)
        {
            const char c = line[i];
            const bool nameCharacter = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '~'
                                    || (c == '@' && i + 1 < line.size() && line[i + 1] == 'w')
                                    || (c == 'w' && i > 0 && line[i - 1] == '@');
            if (nameCharacter)
                current += c;
            else
                flush();
        }
        flush();

        std::vector<Syllable> syllables;
        std::vector<Phoneme> pending; // a word without a vowel, waiting for the next word
        for (auto& word : words)
        {
            const bool hasVowel = std::any_of (word.begin(), word.end(), [] (const Phoneme& p) { return isVowel (p.name); });
            if (! hasVowel)
            {
                pending.insert (pending.end(), word.begin(), word.end());
                continue;
            }
            if (! pending.empty())
            {
                word.insert (word.begin(), pending.begin(), pending.end());
                pending.clear();
            }
            for (auto& s : syllabifyWord (word, rules))
                syllables.push_back (std::move (s));
        }
        if (! pending.empty() && ! syllables.empty())
        {
            auto& last = syllables.back();
            last.coda.insert (last.coda.end(), pending.begin(), pending.end());
            finish (last);
        }

        if (syllables.empty())
            continue;
        lyrics.lineStarts.push_back ((int) lyrics.syllables.size());
        for (auto& s : syllables)
        {
            s.line = lineNumber;
            lyrics.syllables.push_back (std::move (s));
        }
        ++lineNumber;
    }
    return lyrics;
}
} // namespace singer
