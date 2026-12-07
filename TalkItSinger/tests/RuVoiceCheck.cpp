// ruvoice-check: checks the C++ Russian front end against the C# one.
//
//   ruvoice-check say "текст"          what the front end makes of a text
//   ruvoice-check corpus OUT [SCALE]   writes a test corpus, one text per line, from the bundled dictionaries
//   ruvoice-check dump CORPUS OUT      the front end's output for each line, in DumpGolden's format
//   ruvoice-check compare GOLDEN       compares with DumpGolden's output (C#); exit 1 on any difference
//   ruvoice-check selftest             every dictionary key is found again; the dictionaries loaded
//   ruvoice-check syllables CORPUS     how often a word's letters do not pair up with its sung syllables
//
// A golden line is: text TAB phonemes TAB phonemes with word marks TAB stressed text TAB warnings (" | "),
// or text TAB "!FAIL" when the text cannot be written as phonemes. tests/ruvoice-parity.sh runs the lot.

#include "Dictionaries.h"
#include "Text.h"

#include <ruvoice/FrontEnd.h>
#include <singer/Lyrics.h>
#include <singer/RussianText.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace ruvoice;

namespace
{
// --- the C# dump's format -------------------------------------------------

std::string join (const std::vector<std::string>& parts, const char* separator)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
        out += (i > 0 ? separator : "") + parts[i];
    return out;
}

std::string dumpLine (const FrontEnd& frontEnd, const std::string& text)
{
    try
    {
        const auto analysis = frontEnd.analyze (text);
        return text + "\t" + analysis.phonemes (false) + "\t" + analysis.phonemes (true) + "\t"
             + analysis.stressedText() + "\t" + join (analysis.warnings, " | ");
    }
    catch (const std::runtime_error&)
    {
        return text + "\t!FAIL";
    }
    catch (const std::exception& e)
    {
        return text + "\t!CRASH " + e.what();
    }
}

std::vector<std::string> readLines (const char* path)
{
    std::ifstream in (path, std::ios::binary);
    if (! in)
        throw std::runtime_error (std::string ("cannot read ") + path);
    std::vector<std::string> lines;
    for (std::string line; std::getline (in, line);)
        lines.push_back (line);
    return lines;
}

// --- the corpus -------------------------------------------------------------

/** SplitMix64: the same numbers on every platform, unlike <random>'s distributions. */
struct Random
{
    uint64_t state;
    uint64_t next()
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    size_t below (size_t n) { return n == 0 ? 0 : (size_t) (next() % n); }
    bool chance (int percent) { return (int) below (100) < percent; }
    template <typename T> const T& pick (const std::vector<T>& v) { return v[below (v.size())]; }
};

u16 upper (u16v s)
{
    u16 out (s);
    for (auto& c : out)
    {
        if (c >= u'а' && c <= u'я') c = (char16_t) (c - 0x20);
        else if (c == u'ё') c = u'Ё';
        else if (c >= u'a' && c <= u'z') c = (char16_t) (c - 0x20);
    }
    return out;
}

/** A word as people write it: mostly lower case, some capitals, stress marks, е for ё. */
u16 decorate (Random& r, u16 word)
{
    if (r.chance (4))
        for (auto& c : word)
            if (c == u'ё') c = u'е';
    if (r.chance (3) || r.chance (2))
    {
        std::vector<size_t> vowels;
        for (size_t i = 0; i < word.size(); ++i)
            if (isVowel (word[i])) vowels.push_back (i);
        if (! vowels.empty())
        {
            const auto at = r.pick (vowels);
            if (r.chance (50)) word.insert (at, 1, u'+');
            else word.insert (at + 1, 1, (char16_t) 0x301);
        }
    }
    const auto c = r.below (100);
    if (c < 15) word = upper (word.substr (0, 1)) + word.substr (1);
    else if (c < 19) word = upper (word);
    return word;
}

const std::vector<u16> functionWords {
    u"в", u"во", u"на", u"о", u"об", u"обо", u"от", u"по", u"под", u"с", u"со", u"к", u"ко", u"у", u"из", u"за",
    u"до", u"для", u"без", u"при", u"про", u"через", u"над", u"перед", u"между", u"около", u"после", u"среди",
    u"не", u"ни", u"же", u"ли", u"бы", u"ль", u"б", u"ведь", u"вот", u"и", u"а", u"но", u"да", u"или", u"что",
    u"как", u"где", u"когда", u"почему", u"кто", u"это", u"то", u"чтобы", u"если", u"он", u"она", u"оно", u"они",
    u"мы", u"вы", u"я", u"ты", u"мне", u"тебе", u"его", u"её", u"их", u"сегодня", u"завтра", u"вчера", u"было",
    u"будет", u"был", u"была", u"нет", u"больше", u"меньше", u"более", u"менее", u"свыше", u"порядка", u"благодаря",
    u"согласно", u"сквозь", u"спустя", u"мимо", u"ради", u"кроме", u"вместо", u"против", u"вокруг", u"наступило",
};
const std::vector<u16> hyphenTails { u"то", u"нибудь", u"либо", u"ка", u"таки", u"де", u"с" };
const std::vector<u16> latinWords {
    u"hello", u"world", u"OK", u"iPhone", u"TalkIt", u"USB", u"x", u"I", u"a", u"Wi-Fi", u"e-mail", u"YouTube",
    u"the", u"Ableton", u"Live", u"FL", u"Studio", u"VST", u"don't", u"rock'n'roll", u"café", u"naïve", u"Zürich",
    u"MIDI", u"C++", u"mp3", u"x86", u"COVID-19", u"Ltd.", u"vs", u"etc",
};
const std::vector<u16> unitWords {
    u"год", u"году", u"года", u"годов", u"годах", u"век", u"веке", u"века", u"класс", u"классе", u"этаж", u"этаже",
    u"глава", u"главе", u"главы", u"квартира", u"место", u"месте", u"серия", u"серии", u"уровень", u"уровне",
    u"раунд", u"сезоне", u"том", u"выпуске", u"поколение", u"столетия", u"января", u"февраля", u"марта", u"апреля",
    u"мая", u"июня", u"июля", u"августа", u"сентября", u"октября", u"ноября", u"декабря", u"рубль", u"рублей",
    u"рублями", u"доллар", u"долларов", u"евро", u"процент", u"процентов", u"процентах", u"г.", u"гг.", u"г",
    u"раз", u"человек", u"людей", u"минут", u"часа", u"дней", u"лет", u"кошек", u"книги", u"окнами", u"столов",
};
const std::vector<u16> ordinalSuffixes {
    u"й", u"ый", u"ий", u"ой", u"ей", u"го", u"ого", u"его", u"му", u"ому", u"ему", u"м", u"ым", u"им", u"ом",
    u"ем", u"я", u"ая", u"яя", u"ю", u"ую", u"юю", u"е", u"ое", u"ее", u"ые", u"ие", u"х", u"ых", u"их", u"ми",
    u"ыми", u"ими", u"ти", u"ти", u"х", u"ть", u"ка", u"летний",
};
const std::vector<u16> separators { u" ", u" ", u" ", u" ", u" ", u" ", u", ", u", ", u" — ", u" - ", u"; ", u": ",
                                    u". ", u"? ", u"! ", u"... ", u"… ", u" (", u") ", u" «", u"» ", u" \"", u"\" ",
                                    u"?! ", u" ", u"  " };
const std::vector<u16> endings { u".", u".", u".", u"?", u"!", u"", u"", u"…", u"?!", u"...", u",", u":", u";", u"»" };

u16 digits (Random& r, int count)
{
    u16 s;
    for (int i = 0; i < count; ++i)
        s += (char16_t) (u'0' + (i == 0 && count > 1 ? 1 + r.below (9) : r.below (10)));
    return s;
}

u16 number (Random& r)
{
    switch (r.below (22))
    {
        case 0: case 1: case 2: return digits (r, 1 + (int) r.below (3));
        case 3: return digits (r, 1 + (int) r.below (13));
        case 4: { auto s = digits (r, 1 + (int) r.below (3)); for (int g = 0, n = 1 + (int) r.below (3); g < n; ++g) s += (r.chance (70) ? u" " : u" ") + digits (r, 3).substr (0, 3); return s; }
        case 5: return digits (r, 1 + (int) r.below (4)) + (r.chance (60) ? u"," : u".") + digits (r, 1 + (int) r.below (3));
        case 6: return (r.chance (50) ? u"-" : u"−") + digits (r, 1 + (int) r.below (4));
        case 7: return digits (r, 1 + (int) r.below (3)) + u"%";
        case 8: return u"$" + digits (r, 1 + (int) r.below (5));
        case 9: return digits (r, 1 + (int) r.below (5)) + (r.chance (50) ? u" $" : u"$");
        case 10: return digits (r, 1 + (int) r.below (4)) + (r.chance (50) ? u" €" : u"₽");
        case 11: return digits (r, 1 + (int) r.below (4)) + u"-" + r.pick (ordinalSuffixes);
        case 12: { const u16 h = r.chance (50) ? digits (r, 1) : u16 (1, (char16_t) (u'0' + r.below (3))) + digits (r, 1).substr (0, 1);
                   return h + u":" + (char16_t) (u'0' + r.below (7)) + (char16_t) (u'0' + r.below (10)); }
        case 13: return u16 (1, (char16_t) (u'0' + r.below (4))) + (char16_t) (u'0' + r.below (10)) + u"."
                      + (char16_t) (u'0' + r.below (2)) + (char16_t) (u'0' + r.below (10)) + u"." + (r.chance (80) ? digits (r, 4) : digits (r, 2));
        case 14: return u16 (1, (char16_t) (u'1' + r.below (9))) + u"." + (char16_t) (u'0' + r.below (2)) + (char16_t) (u'1' + r.below (9));
        case 15: return u"№ " + digits (r, 1 + (int) r.below (3));
        case 16: return u16 (r.chance (50) ? u"1" : u"2") + (char16_t) (u'0' + r.below (10)) + digits (r, 2).substr (0, 2);
        case 17: return digits (r, 1) + u"/" + digits (r, 1);
        case 18: return digits (r, 1) + u"." + digits (r, 3) + u"." + digits (r, 3);
        case 19: return digits (r, 2) + u"-" + digits (r, 2);
        case 20: return digits (r, 4) + u"-е";
        default: return u"0" + digits (r, 1 + (int) r.below (3));
    }
}

struct Pools
{
    std::vector<u16> dictionary, nouns, homographs;
};

u16 word (Random& r, const Pools& p)
{
    const auto c = r.below (100);
    if (c < 45) return decorate (r, r.pick (p.dictionary));
    if (c < 60) return decorate (r, r.pick (p.nouns));
    if (c < 78) return decorate (r, r.pick (functionWords));
    if (c < 85) return decorate (r, r.pick (p.homographs));
    if (c < 91) return number (r);
    if (c < 94) return r.pick (latinWords);
    if (c < 97) return decorate (r, r.pick (p.dictionary)) + u"-" + r.pick (hyphenTails);
    return decorate (r, r.pick (p.nouns)) + u"-" + decorate (r, r.pick (p.dictionary));
}

u16 phrase (Random& r, const Pools& p, int maxWords)
{
    u16 text;
    const int n = 1 + (int) r.below ((size_t) maxWords);
    for (int i = 0; i < n; ++i)
    {
        if (i > 0) text += r.pick (separators);
        text += word (r, p);
    }
    return text + r.pick (endings);
}

u16 numberPhrase (Random& r, const Pools& p)
{
    u16 text;
    if (r.chance (60)) text += r.pick (functionWords) + u" ";
    if (r.chance (15)) text += decorate (r, r.pick (p.dictionary)) + u" ";
    text += number (r);
    const auto c = r.below (100);
    if (c < 35) text += u" " + r.pick (unitWords);
    else if (c < 70) text += u" " + r.pick (p.nouns);
    else if (c < 80) text += u" " + r.pick (p.dictionary);
    if (r.chance (30)) text += r.pick (separators) + word (r, p);
    return text + r.pick (endings);
}

/** Text the tokenizer must survive: any mix of scripts, marks, symbols and spacing. */
u16 noise (Random& r)
{
    static const u16 alphabet = u"абвгдеёжзийклмнопрстуфхцчшщъыьэюяАБВЁЖЭЯ   ---+'’`\".,!?…:;()«»[]{}0123456789"
                                u"abcxyzQWÉ̀ѐѝ  —–−№%$€₽&@#/*\\|~^_=<>"
                                u"ÄéßΩдњєїґ中";
    u16 text;
    const int n = 1 + (int) r.below (40);
    for (int i = 0; i < n; ++i)
    {
        if (r.chance (3)) { text += u"\U0001F600"; continue; }
        text += alphabet[r.below (alphabet.size())];
    }
    return text;
}

bool hasControl (const u16& s)
{
    for (auto c : s)
        if (c == u'\n' || c == u'\r' || c == u'\t' || c == 0x85 || c == 0x2028 || c == 0x2029) return true;
    return false;
}

int writeCorpus (const char* path, int scale)
{
    const auto res = stressDictionaryResource();
    const CompactStressDictionary dictionary (res.data, res.size);
    const auto nounRes = nounLexiconResource();
    const NounLexicon nouns (nounRes.data, nounRes.size);
    const auto homographRes = homographResource();
    const HomographTable homographs (homographRes.data, homographRes.size);

    Pools p;
    dictionary.entries().forEachKey ([&] (u16v key, int) {
        const auto found = dictionary.find (key);
        p.dictionary.push_back (found ? found->letters : u16 (key));
    });
    nouns.entries().forEachKey ([&] (u16v key, int) { p.nouns.emplace_back (key); });
    homographs.entries().forEachKey ([&] (u16v key, int) { p.homographs.emplace_back (key); });

    Random r { 20261207 };
    std::vector<u16> lines;
    const size_t singles = (size_t) 2500 * (size_t) scale;
    for (size_t i = 0; i < singles; ++i)
        lines.push_back (p.dictionary[i * p.dictionary.size() / singles]);
    for (size_t i = 0; i < singles / 5; ++i)
        lines.push_back (p.nouns[i * p.nouns.size() / (singles / 5)]);
    for (const auto& h : p.homographs)
    {
        lines.push_back (h);
        for (int k = 0; k < 3; ++k)
            lines.push_back (r.pick (functionWords) + u" " + h + (r.chance (50) ? u" " + r.pick (p.nouns) : u16()) + r.pick (endings));
    }
    for (int i = 0; i < 3000 * scale; ++i) lines.push_back (phrase (r, p, 12));
    for (int i = 0; i < 600 * scale; ++i) lines.push_back (numberPhrase (r, p));
    for (int i = 0; i < 150 * scale; ++i) lines.push_back (noise (r));
    for (int i = 0; i < 50 * scale; ++i) lines.push_back (phrase (r, p, 80));

    std::ofstream out (path, std::ios::binary);
    size_t written = 0;
    for (const auto& line : lines)
    {
        if (hasControl (line)) continue; // one text per line, and .NET's ReadLine splits on these too
        out << toUtf8 (line) << '\n';
        ++written;
    }
    std::printf ("%zu lines (%zu dictionary forms, %zu nouns, %zu homographs)\n", written, p.dictionary.size(),
                 p.nouns.size(), p.homographs.size());
    return 0;
}

// --- the commands -------------------------------------------------------------

int say (const FrontEnd& frontEnd, const std::string& text)
{
    try
    {
        const auto a = frontEnd.analyze (text);
        std::printf ("stress:   %s\nphonemes: %s\nmarks:    %s\n", a.stressedText().c_str(), a.phonemes().c_str(),
                     a.phonemes (true).c_str());
        for (const auto& phrase : a.phrases)
            for (const auto& w : phrase.words)
                std::printf ("  [%d+%d] %-20s %s%s\n", w.start, w.length, w.spelling.c_str(), w.phonemes.c_str(),
                             w.latin ? "  (latin)" : "");
        for (const auto& warning : a.warnings)
            std::printf ("warning:  %s\n", warning.c_str());
        return 0;
    }
    catch (const std::exception& e)
    {
        std::printf ("failed: %s\n", e.what());
        return 1;
    }
}

int dump (const FrontEnd& frontEnd, const char* corpus, const char* path)
{
    const auto lines = readLines (corpus);
    std::ofstream out (path, std::ios::binary);
    const auto t0 = std::chrono::steady_clock::now();
    for (const auto& line : lines)
        out << dumpLine (frontEnd, line) << '\n';
    const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("%zu lines in %.0f ms (%.1f us a line)\n", lines.size(), ms, 1000.0 * ms / (double) lines.size());
    return 0;
}

int compare (const FrontEnd& frontEnd, const char* golden)
{
    const auto lines = readLines (golden);
    int differences = 0, shown = 0;
    for (const auto& expected : lines)
    {
        const auto tab = expected.find ('\t');
        if (tab == std::string::npos) continue;
        const auto actual = dumpLine (frontEnd, expected.substr (0, tab));
        if (actual == expected) continue;
        ++differences;
        if (shown++ < 25)
            std::printf ("C#:  %s\nC++: %s\n\n", expected.c_str(), actual.c_str());
    }
    std::printf ("%zu lines, %d differ\n", lines.size(), differences);
    return differences == 0 && ! lines.empty() ? 0 : 1;
}

int selftest (const FrontEnd& frontEnd)
{
    int failures = 0;
    for (const auto& e : frontEnd.loadErrors())
    {
        std::printf ("load error: %s\n", e.c_str());
        ++failures;
    }
    const auto check = [&] (const PrefixTable& table, const char* name) {
        int keys = 0, missing = 0;
        table.forEachKey ([&] (u16v key, int payload) {
            ++keys;
            if (table.find (key) != payload) ++missing;
        });
        std::printf ("%s: %d keys of %d, %d not found again\n", name, keys, table.count(), missing);
        if (keys != table.count() || missing != 0) ++failures;
    };
    const auto a = stressDictionaryResource(), b = nounLexiconResource(), c = homographResource();
    check (CompactStressDictionary (a.data, a.size).entries(), "ru_stress.dict");
    check (NounLexicon (b.data, b.size).entries(), "ru_nouns.dict");
    check (HomographTable (c.data, c.size).entries(), "ru_homographs.dict");
    std::printf (failures == 0 ? "ok\n" : "FAILED\n");
    return failures == 0 ? 0 : 1;
}
int syllables (const char* corpus)
{
    const auto lines = readLines (corpus);
    size_t words = 0, unpaired = 0, shown = 0;
    std::vector<std::string> one (1);
    for (const auto& line : lines)
    {
        one[0] = line;
        const auto text = singer::readRussian (one);
        for (const auto& wordLine : text.lines)
            for (const auto& word : wordLine)
            {
                if (word.spelling.empty()) continue;
                ++words;
                const auto lyrics = singer::buildLyrics ({ { word } }, singer::SyllableRules::Russian);
                if (lyrics.syllables.empty())
                {
                    --words; // no vowel: it joins a neighbour
                    continue;
                }
                if (! lyrics.syllables.empty() && ! singer::splitSpelling (word.spelling, lyrics.syllables.size()).empty())
                    continue;
                ++unpaired;
                if (shown++ < 40)
                {
                    std::string sung;
                    for (const auto& s : lyrics.syllables) sung += (sung.empty() ? "" : "-") + s.display;
                    std::printf ("%-24s %-24s %s\n", word.spelling.c_str(), word.phonemes.c_str(), sung.c_str());
                }
            }
    }
    std::printf ("%zu spelled words, %zu do not pair up (%.3f%%)\n", words, unpaired,
                 words ? 100.0 * (double) unpaired / (double) words : 0.0);
    return 0;
}

int lyricsOf (const std::string& text)
{
    const auto read = singer::readRussian ({ text });
    const auto lyrics = singer::buildLyrics (read.lines, singer::SyllableRules::Russian);
    std::string shownText, sung;
    for (size_t i = 0; i < lyrics.syllables.size(); ++i)
    {
        const auto& s = lyrics.syllables[i];
        shownText += (i == 0 ? "" : s.startsWord ? "  " : "-") + s.display;
        sung += (i == 0 ? "" : " | ") + s.phonemes;
    }
    std::printf ("%s\n%s\n", shownText.c_str(), sung.c_str());
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string command = argc > 1 ? argv[1] : "";
    try
    {
        if (command == "corpus" && argc >= 3)
            return writeCorpus (argv[2], argc > 3 ? std::atoi (argv[3]) : 10);

        const auto t0 = std::chrono::steady_clock::now();
        const FrontEnd frontEnd (singer::nativeEnglishPhonemizer());
        const auto loadMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        if (command == "say" && argc >= 3)
        {
            std::printf ("loaded in %.0f ms\n", loadMs);
            return say (frontEnd, argv[2]);
        }
        if (command == "dump" && argc >= 4) return dump (frontEnd, argv[2], argv[3]);
        if (command == "compare" && argc >= 3) return compare (frontEnd, argv[2]);
        if (command == "selftest") return selftest (frontEnd);
        if (command == "syllables" && argc >= 3) return syllables (argv[2]);
        if (command == "lyrics" && argc >= 3) return lyricsOf (argv[2]);
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "ruvoice-check: %s\n", e.what());
        return 1;
    }
    std::fprintf (stderr, "usage: ruvoice-check say TEXT | corpus OUT [SCALE] | dump CORPUS OUT | compare GOLDEN | selftest | syllables CORPUS | lyrics TEXT\n");
    return 2;
}
