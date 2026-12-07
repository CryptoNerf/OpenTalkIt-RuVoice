#include "singer/Lyrics.h"

#include "Utf8.h"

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

namespace
{
/** A line's words: runs of name characters; punctuation and spaces separate them. */
std::vector<std::vector<Phoneme>> phonemeWords (const std::string& line, std::vector<std::string>& problems)
{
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
            problems.push_back (current);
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
    return words;
}

struct Item
{
    std::vector<Phoneme> phonemes;
    std::string spelling; // empty: shown as phonemes
};

/** How a word without a vowel is shown when it joins its neighbour. */
std::string shown (const Item& item)
{
    if (item.spelling.empty())
        return lower (writePhonemes (item.phonemes));
    std::string out;
    for (const char c : item.spelling)
        if (c != '+')
            out += c;
    return out;
}

void addLine (Lyrics& lyrics, const std::vector<Item>& items, SyllableRules rules, int& lineNumber)
{
    std::vector<Syllable> syllables;
    std::vector<Phoneme> pending; // words without a vowel, waiting for the next word
    std::string pendingText;
    bool pendingSpelled = false; // shown as letters, apart from the word it joins
    bool lastSpelled = false;
    for (const auto& item : items)
    {
        const bool hasVowel = std::any_of (item.phonemes.begin(), item.phonemes.end(),
                                           [] (const Phoneme& p) { return isVowel (p.name); });
        if (! hasVowel)
        {
            pending.insert (pending.end(), item.phonemes.begin(), item.phonemes.end());
            pendingText += (pendingText.empty() ? "" : " ") + shown (item);
            pendingSpelled = pendingSpelled || ! item.spelling.empty();
            continue;
        }
        auto word = pending;
        word.insert (word.end(), item.phonemes.begin(), item.phonemes.end());
        auto parts = syllabifyWord (word, rules);
        const auto letters = item.spelling.empty() ? std::vector<std::string>() : splitSpelling (item.spelling, parts.size());
        lastSpelled = ! letters.empty();
        if (lastSpelled)
        {
            for (size_t k = 0; k < parts.size(); ++k)
                parts[k].display = letters[k];
            if (! pendingText.empty())
                parts[0].display = pendingText + " " + parts[0].display;
        }
        else if (pendingSpelled)
        {
            // The word's own first syllable, without the joined word's phonemes.
            parts[0].display = pendingText + " " + syllabifyWord (item.phonemes, rules)[0].display;
        }
        pending.clear();
        pendingText.clear();
        pendingSpelled = false;
        for (auto& s : parts)
            syllables.push_back (std::move (s));
    }
    if (! pending.empty() && ! syllables.empty())
    {
        auto& last = syllables.back();
        const auto display = last.display;
        last.coda.insert (last.coda.end(), pending.begin(), pending.end());
        finish (last);
        if (lastSpelled || pendingSpelled)
            last.display = display + " " + pendingText;
    }

    if (syllables.empty())
        return;
    lyrics.lineStarts.push_back ((int) lyrics.syllables.size());
    for (auto& s : syllables)
    {
        s.line = lineNumber;
        lyrics.syllables.push_back (std::move (s));
    }
    ++lineNumber;
}

bool isRussianVowel (char32_t c)
{
    return std::u32string_view (U"аеёиоуыэюя").find (c) != std::u32string_view::npos;
}

bool isRussianSonorant (char32_t c)
{
    return c == U'л' || c == U'м' || c == U'н' || c == U'р' || c == U'й';
}

bool isSign (char32_t c)
{
    return c == U'ь' || c == U'ъ';
}

bool isLetter (char32_t c)
{
    return (c >= U'а' && c <= U'я') || c == U'ё' || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z')
        || (c >= U'А' && c <= U'Я') || c == U'Ё';
}
} // namespace

std::vector<std::string> splitSpelling (const std::string& spelling, size_t count)
{
    std::u32string text, letters;
    if (count == 0 || ! utf8::decode (spelling, text))
        return {};
    int stress = -1;
    for (const auto c : text)
    {
        if (c == U'+')
            stress = (int) letters.size();
        else if (isLetter (c))
            letters += c;
    }
    std::vector<size_t> vowels;
    for (size_t i = 0; i < letters.size(); ++i)
        if (isRussianVowel (letters[i]))
            vowels.push_back (i);
    if (vowels.size() != count)
        return {};

    // Open syllables, as syllabifyWord's Russian rules: the consonants between
    // two vowels start the next syllable, except a sonorant before another
    // consonant ("кар-та", "чай-ник"); ь and ъ stay with the letter before them.
    std::vector<size_t> starts { 0 };
    for (size_t k = 0; k + 1 < vowels.size(); ++k)
    {
        std::vector<size_t> consonants;
        for (size_t i = vowels[k] + 1; i < vowels[k + 1]; ++i)
            if (! isSign (letters[i]))
                consonants.push_back (i);
        size_t split = vowels[k] + 1;
        if (consonants.size() >= 2 && isRussianSonorant (letters[consonants[0]]))
        {
            split = consonants[0] + 1;
            while (split < vowels[k + 1] && isSign (letters[split]))
                ++split;
        }
        starts.push_back (split);
    }

    std::vector<std::string> parts;
    for (size_t k = 0; k < starts.size(); ++k)
    {
        const auto end = k + 1 < starts.size() ? starts[k + 1] : letters.size();
        std::u32string part;
        for (size_t i = starts[k]; i < end; ++i)
        {
            part += letters[i];
            // The stress, where the word has a choice and ё does not show it.
            if ((int) i == stress && count > 1 && isRussianVowel (letters[i]) && letters[i] != U'ё')
                part += U'́';
        }
        parts.push_back (utf8::encode (part));
    }
    return parts;
}

Lyrics buildLyrics (const std::vector<std::string>& phonemeLines, SyllableRules rules)
{
    Lyrics lyrics;
    int lineNumber = 0;
    for (const auto& line : phonemeLines)
    {
        std::vector<Item> items;
        for (auto& word : phonemeWords (line, lyrics.problems))
            items.push_back ({ std::move (word), {} });
        addLine (lyrics, items, rules, lineNumber);
    }
    return lyrics;
}

Lyrics buildLyrics (const std::vector<std::vector<LyricWord>>& lines, SyllableRules rules)
{
    Lyrics lyrics;
    int lineNumber = 0;
    for (const auto& line : lines)
    {
        std::vector<Item> items;
        for (const auto& word : line)
        {
            auto words = phonemeWords (word.phonemes, lyrics.problems);
            const bool one = words.size() == 1;
            for (auto& w : words)
                items.push_back ({ std::move (w), one ? word.spelling : std::string() });
        }
        addLine (lyrics, items, rules, lineNumber);
    }
    return lyrics;
}
} // namespace singer
