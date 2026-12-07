#include "Phonetics.h"

#include <algorithm>
#include <array>
#include <functional>
#include <stdexcept>

namespace ruvoice
{
// --- RuPhones -----------------------------------------------------------

namespace
{
using P = RuPhone;

bool isVowelPhone (P p) { return p <= P::Ih; }
bool isFrontVowel (P p) { return p == P::E || p == P::I || p == P::Ih; }

bool isSoft (P p)
{
    switch (p)
    {
        case P::Pj: case P::Bj: case P::Tj: case P::Dj: case P::Kj: case P::Gj: case P::Fj: case P::Vj: case P::Sj:
        case P::Zj: case P::Mj: case P::Nj: case P::Lj: case P::Rj: case P::Xj: case P::Ch: case P::Shch: case P::J:
            return true;
        default:
            return false;
    }
}

bool isPairedHard (P p) { return p >= P::P && p <= P::Xj && ((int) p - (int) P::P) % 2 == 0; }
P soften (P p) { return isPairedHard (p) ? (P) ((int) p + 1) : p; }
P harden (P p) { return p >= P::P && p <= P::Xj && ((int) p - (int) P::P) % 2 == 1 ? (P) ((int) p - 1) : p; }
bool isHardOnly (P p) { return p == P::Zh || p == P::Sh || p == P::Ts; }

bool isObstruent (P p)
{
    const auto h = harden (p);
    return h == P::P || h == P::B || h == P::T || h == P::D || h == P::K || h == P::G || h == P::F || h == P::V
        || h == P::S || h == P::Z || h == P::X || p == P::Sh || p == P::Zh || p == P::Ts || p == P::Ch || p == P::Shch;
}

bool isVoicedObstruent (P p)
{
    const auto h = harden (p);
    return h == P::B || h == P::D || h == P::G || h == P::V || h == P::Z || p == P::Zh;
}

P devoice (P p)
{
    if (p == P::Zh) return P::Sh;
    const bool soft = isSoft (p);
    const auto h0 = harden (p);
    P h = h0;
    switch (h0)
    {
        case P::B: h = P::P; break;
        case P::D: h = P::T; break;
        case P::G: h = P::K; break;
        case P::V: h = P::F; break;
        case P::Z: h = P::S; break;
        default: break;
    }
    return h == h0 ? p : soft ? soften (h) : h;
}

P voice (P p)
{
    if (p == P::Sh) return P::Zh;
    const bool soft = isSoft (p);
    const auto h0 = harden (p);
    P h = h0;
    switch (h0)
    {
        case P::P: h = P::B; break;
        case P::T: h = P::D; break;
        case P::K: h = P::G; break;
        case P::F: h = P::V; break;
        case P::S: h = P::Z; break;
        default: break;
    }
    return h == h0 ? p : soft ? soften (h) : h;
}

const char* plainName (P hard)
{
    switch (hard)
    {
        case P::P: return "P"; case P::B: return "B"; case P::T: return "T"; case P::D: return "D";
        case P::K: return "K"; case P::G: return "G"; case P::F: return "F"; case P::V: return "V";
        case P::S: return "S"; case P::Z: return "Z"; case P::M: return "M"; case P::N: return "N";
        default: return "?";
    }
}
} // namespace

// --- RussianG2P ---------------------------------------------------------

namespace
{
enum class VowelClass : uint8_t { A, O, U, E, I, Y };

struct Seg
{
    bool isVowel = false;
    P consonant = P::P;
    VowelClass vowel = VowelClass::A;
    bool stressed = false;
    int word = 0;
    P result = P::A;
};

struct Letter
{
    char16_t c;
    bool stressed;
};

struct Rewrite
{
    u16 pre, target, replacement, post;
    bool atEnd = false;
    std::function<bool (u16v)> when;
};

const std::unordered_set<u16> genitiveGoExceptions { u"много", u"немного", u"строго", u"нестрого", u"убого", u"дорого",
                                                     u"недорого", u"итого", u"полого", u"отлого" };
const std::unordered_set<u16> chnAsShn { u"конечно", u"скучно", u"скучный", u"скучная", u"скучное", u"нарочно",
                                         u"яичница", u"яичницу", u"яичницы", u"скворечник", u"прачечная", u"горчичник",
                                         u"пустячный" };

const std::vector<Rewrite>& rewrites()
{
    static const std::vector<Rewrite> list {
        // -ого/-его and сегодня: г is read [в].
        { u"о", u"г", u"в", u"о", true, [] (u16v w) { return genitiveGoExceptions.count (u16 (w)) == 0; } },
        { u"е", u"г", u"в", u"о", true, {} },
        { u"се", u"г", u"в", u"одн", false, {} },
        // что, чтобы, ничто: [шт].
        { u"", u"ч", u"ш", u"т", false,
          [] (u16v w) { return w == u"что" || w == u"чтобы" || w == u"чтоб" || endsWith (w, u"что"); } },
        { u"", u"ч", u"ш", u"н", false, [] (u16v w) { return chnAsShn.count (u16 (w)) > 0; } },
        // -тся/-ться: [ца].
        { u"", u"тьс", u"ц", u"я", true, {} },
        { u"", u"тс", u"ц", u"я", true, {} },
        // сч, зч, жч: [щ].
        { u"", u"сч", u"щ", u"", false, {} }, { u"", u"зч", u"щ", u"", false, {} }, { u"", u"жч", u"щ", u"", false, {} },
        // Unpronounced consonants.
        { u"с", u"т", u"", u"н", false, {} }, { u"з", u"д", u"", u"н", false, {} }, { u"", u"л", u"", u"нц", false, {} },
        { u"р", u"д", u"", u"ц", false, {} }, { u"у", u"в", u"", u"ств", false, {} }, { u"а", u"в", u"", u"ств", false, {} },
        { u"н", u"д", u"", u"ск", false, {} }, { u"н", u"т", u"", u"ск", false, {} }, { u"с", u"т", u"", u"лив", false, {} },
        // мягкий, мягче: [хк], [хч].
        { u"", u"г", u"х", u"к", false, {} }, { u"", u"г", u"х", u"ч", false, {} },
    };
    return list;
}

u16 lettersText (const std::vector<Letter>& letters)
{
    u16 text;
    text.reserve (letters.size());
    for (const auto& l : letters) text += l.c;
    return text;
}

std::vector<Letter> applyRewrites (const StressedWord& word)
{
    std::vector<Letter> letters;
    for (size_t i = 0; i < word.letters.size(); ++i)
        letters.push_back ({ word.letters[i], (int) i == word.stress });
    const u16v plain = word.letters;
    for (const auto& rule : rewrites())
    {
        if (rule.when && ! rule.when (plain)) continue;
        auto text = lettersText (letters);
        const auto pattern = rule.pre + rule.target + rule.post;
        long at = rule.atEnd ? (endsWith (text, pattern) ? (long) (text.size() - pattern.size()) : -1)
                             : (long) (text.find (pattern) == u16::npos ? -1 : (long) text.find (pattern));
        while (at >= 0)
        {
            const auto start = (size_t) at + rule.pre.size();
            letters.erase (letters.begin() + (long) start, letters.begin() + (long) (start + rule.target.size()));
            std::vector<Letter> replacement;
            for (const auto c : rule.replacement) replacement.push_back ({ c, false });
            letters.insert (letters.begin() + (long) start, replacement.begin(), replacement.end());
            if (rule.atEnd) break;
            text = lettersText (letters);
            const auto found = text.find (pattern, start + rule.replacement.size());
            at = found == u16::npos ? -1 : (long) found;
        }
    }
    return letters;
}

std::optional<P> consonantFor (char16_t c)
{
    switch (c)
    {
        case u'б': return P::B; case u'в': return P::V; case u'г': return P::G; case u'д': return P::D;
        case u'ж': return P::Zh; case u'з': return P::Z; case u'к': return P::K; case u'л': return P::L;
        case u'м': return P::M; case u'н': return P::N; case u'п': return P::P; case u'р': return P::R;
        case u'с': return P::S; case u'т': return P::T; case u'ф': return P::F; case u'х': return P::X;
        case u'ц': return P::Ts; case u'ч': return P::Ch; case u'ш': return P::Sh; case u'щ': return P::Shch;
        case u'й': return P::J;
        default: return std::nullopt;
    }
}

void appendWord (std::vector<Seg>& segs, const std::vector<Letter>& letters, int word)
{
    // After ь or ъ an iotated vowel starts with [j]: семья, подъезд, воробьи.
    bool separated = false;
    for (size_t j = 0; j < letters.size(); ++j)
    {
        const auto [c, stressed] = letters[j];
        Seg* last = segs.empty() ? nullptr : &segs.back();
        const bool afterOwnConsonant = j > 0 && last != nullptr && ! last->isVowel && last->word == word && ! separated;

        if (const auto consonant = consonantFor (c))
        {
            Seg s;
            s.consonant = *consonant;
            s.word = word;
            segs.push_back (s);
            separated = false;
            continue;
        }
        if (c == u'ь')
        {
            if (last != nullptr && ! last->isVowel && last->word == word) last->consonant = soften (last->consonant);
            separated = true;
            continue;
        }
        if (c == u'ъ')
        {
            separated = true;
            continue;
        }

        VowelClass vowel;
        switch (c)
        {
            case u'а': vowel = VowelClass::A; break;
            case u'о': vowel = VowelClass::O; break;
            case u'у': vowel = VowelClass::U; break;
            case u'ы': vowel = VowelClass::Y; break;
            case u'э': vowel = VowelClass::E; break;
            case u'е': case u'ё': case u'ю': case u'я':
                vowel = c == u'е' ? VowelClass::E : c == u'ё' ? VowelClass::O : c == u'ю' ? VowelClass::U : VowelClass::A;
                if (afterOwnConsonant) last->consonant = soften (last->consonant);
                else
                {
                    Seg s;
                    s.consonant = P::J;
                    s.word = word;
                    segs.push_back (s);
                }
                break;
            case u'и':
                vowel = VowelClass::I;
                if (afterOwnConsonant)
                {
                    if (isHardOnly (last->consonant)) vowel = VowelClass::Y;
                    else last->consonant = soften (last->consonant);
                }
                else if (separated)
                {
                    Seg s;
                    s.consonant = P::J;
                    s.word = word;
                    segs.push_back (s);
                }
                else if (j == 0 && last != nullptr && ! last->isVowel && ! isSoft (last->consonant))
                    vowel = VowelClass::Y; // в игре [vɨ], с Иваном [sɨ]
                break;
            default:
                continue; // letters outside Russian are skipped
        }
        Seg s;
        s.isVowel = true;
        s.vowel = vowel;
        s.stressed = stressed;
        s.word = word;
        segs.push_back (s);
        separated = false;
    }
}

/** Regressive voicing assimilation and final devoicing; в/вь assimilate but never trigger. */
void assimilateVoicing (std::vector<Seg>& segs)
{
    for (int i = (int) segs.size() - 1; i >= 0; --i)
    {
        auto& s = segs[(size_t) i];
        if (s.isVowel || ! isObstruent (s.consonant)) continue;
        if (i == (int) segs.size() - 1)
        {
            s.consonant = devoice (s.consonant);
            continue;
        }
        const auto& next = segs[(size_t) i + 1];
        if (next.isVowel || ! isObstruent (next.consonant)) continue;
        if (isVoicedObstruent (next.consonant))
        {
            if (harden (next.consonant) != P::V) s.consonant = voice (s.consonant);
        }
        else
            s.consonant = devoice (s.consonant);
    }
}

/** Double consonants are read single: касса, с сыром. */
void collapseDoubles (std::vector<Seg>& segs)
{
    for (int i = (int) segs.size() - 1; i > 0; --i)
    {
        if (segs[(size_t) i].isVowel || segs[(size_t) i - 1].isVowel) continue;
        if (harden (segs[(size_t) i].consonant) != harden (segs[(size_t) i - 1].consonant)) continue;
        segs[(size_t) i].word = std::max (segs[(size_t) i].word, segs[(size_t) i - 1].word);
        segs.erase (segs.begin() + i - 1);
    }
}

/** Unstressed vowels: аканье, иканье, and [ɨ] for е and и after ж ш ц. */
void reduce (std::vector<Seg>& segs)
{
    std::vector<size_t> vowels;
    for (size_t i = 0; i < segs.size(); ++i)
        if (segs[i].isVowel) vowels.push_back (i);
    for (size_t v = 0; v < vowels.size(); ++v)
    {
        const auto index = vowels[v];
        auto& s = segs[index];
        const Seg* prev = index > 0 ? &segs[index - 1] : nullptr;
        const bool prevSoft = prev != nullptr && ! prev->isVowel && isSoft (prev->consonant);
        const bool prevHardOnly = prev != nullptr && ! prev->isVowel && isHardOnly (prev->consonant);

        if (s.stressed)
        {
            switch (s.vowel)
            {
                case VowelClass::A: s.result = P::A; break;
                case VowelClass::O: s.result = P::O; break;
                case VowelClass::U: s.result = P::U; break;
                case VowelClass::E: s.result = P::E; break;
                case VowelClass::Y: s.result = P::Y; break;
                default: s.result = prevHardOnly ? P::Y : P::I; break;
            }
            continue;
        }

        const bool firstPretonic = v + 1 < vowels.size() && segs[vowels[v + 1]].stressed;
        bool posttonic = false;
        for (size_t k = 0; k < v; ++k) posttonic = posttonic || segs[vowels[k]].stressed;
        const bool wordInitial = index == 0;
        const bool wordFinal = index == segs.size() - 1;
        switch (s.vowel)
        {
            case VowelClass::U: s.result = P::U; break;
            case VowelClass::Y: s.result = P::Y; break;
            case VowelClass::I: s.result = prevHardOnly ? P::Y : P::Ih; break;
            case VowelClass::E:
                // жена [ɨ] before the stress, сердце [ə] after it.
                s.result = prevHardOnly ? (posttonic ? P::Schwa : P::Y) : P::Ih;
                break;
            default: // A, O
                if (prevSoft) s.result = wordFinal ? P::Schwa : P::Ih; // часы [ɪ], but final неделя [ə]
                else s.result = firstPretonic || wordInitial ? P::Ah : P::Schwa;
                break;
        }
    }
}
} // namespace

std::vector<PhoneToken> convertToPhones (const std::vector<StressedWord>& words)
{
    std::vector<Seg> segs;
    for (size_t w = 0; w < words.size(); ++w)
        appendWord (segs, applyRewrites (words[w]), (int) w);
    assimilateVoicing (segs);
    collapseDoubles (segs);
    reduce (segs);
    std::vector<PhoneToken> out;
    out.reserve (segs.size());
    for (const auto& s : segs)
        out.push_back ({ s.isVowel ? s.result : s.consonant, s.isVowel && s.stressed, s.word });
    return out;
}

// --- SoftVoice ----------------------------------------------------------

namespace
{
constexpr std::array<std::string_view, 45> twoCharacterNames {
    "/H", "/C", "@w", "AA", "AE", "AH", "AO", "AW", "AX", "AY", "CH", "CX", "DH", "DX", "EH", "EY", "ER", "EW",
    "EO", "HH", "IX", "IH", "IM", "IN", "IL", "IY", "IW", "LX", "NX", "OW", "OH", "OY", "OE", "QX", "RX", "R~",
    "SH", "TH", "UH", "UW", "UN", "UM", "UL", "WH", "ZH",
};
constexpr std::string_view oneCharacterNames = "\"'()*,-.0123456789:?BCDFGJKLMNPQRSTVWYZ";

bool inventoryVowel (std::string_view n)
{
    static constexpr std::array<std::string_view, 18> vowels { "IY", "IH", "EH", "AE", "AA", "AH", "AO", "UH", "AX",
                                                               "IX", "ER", "EY", "AY", "OY", "AW", "OW", "UW", "OH" };
    return std::find (vowels.begin(), vowels.end(), n) != vowels.end();
}

bool offersSecond (std::string_view word, size_t i)
{
    if (word[i + 1] != 'H') return true;
    size_t run = 0;
    for (auto k = i + 1; k < word.size() && word[k] == 'H'; ++k) ++run;
    return run % 2 == 1;
}

/** SoftVoiceInventory.Parse: names (stress digits and punctuation are names too), or nullopt. */
std::optional<std::vector<std::string>> parseNames (std::string_view word)
{
    std::vector<std::string> names;
    size_t i = 0;
    while (i < word.size())
    {
        size_t taken = 1;
        if (i + 1 < word.size() && offersSecond (word, i)
            && std::find (twoCharacterNames.begin(), twoCharacterNames.end(), word.substr (i, 2)) != twoCharacterNames.end())
            taken = 2;
        const auto name = word.substr (i, taken);
        if (taken == 1 && oneCharacterNames.find (name[0]) == std::string_view::npos) return std::nullopt;
        names.emplace_back (name);
        i += taken;
    }
    return names;
}

std::string join (const std::vector<std::string>& names)
{
    std::string word;
    for (const auto& n : names) word += n;
    const auto parsed = parseNames (word);
    if (! parsed || *parsed != names)
        throw std::runtime_error ("The phoneme word \"" + word + "\" would not read back as its names.");
    return word;
}

// The English carrier, plain palatalisation (CarrierProfiles.cs).
const char* englishVowel (P vowel)
{
    switch (vowel)
    {
        case P::A: return "AA"; case P::O: return "AO"; case P::U: return "UW"; case P::E: return "EH"; case P::I: return "IY";
        case P::Y: return "IH"; case P::Ah: return "AH"; case P::Schwa: return "AX"; case P::Ih: return "IH";
        default: throw std::runtime_error ("not a vowel");
    }
}

void mapPhone (P phone, std::optional<P> previous, std::optional<P> next, std::vector<std::string>& names)
{
    if (isVowelPhone (phone))
    {
        names.emplace_back (englishVowel (phone));
        return;
    }
    const auto hard = harden (phone);
    switch (hard)
    {
        case P::L:
        {
            // Hard л is velarised: LX after a vowel and not before one (стол, волк).
            const bool afterVowel = previous && isVowelPhone (*previous);
            const bool beforeVowel = next && isVowelPhone (*next);
            names.emplace_back (! isSoft (phone) && afterVowel && ! beforeVowel ? "LX" : "L");
            break;
        }
        case P::R: names.emplace_back ("R"); break;
        case P::X: names.emplace_back ("/H"); break;
        case P::Ts: names.emplace_back ("T"); names.emplace_back ("S"); break;
        case P::Sh: case P::Shch: names.emplace_back ("SH"); break;
        case P::Zh: names.emplace_back ("ZH"); break;
        case P::Ch: names.emplace_back ("CH"); break;
        case P::J: names.emplace_back ("Y"); break;
        default: names.emplace_back (plainName (hard)); break;
    }
    // Softness: a glide before a back vowel; nothing before a front vowel. ч needs none.
    const bool needsGlide = (isSoft (phone) || phone == P::Shch) && phone != P::J && phone != P::Ch;
    if (needsGlide && next && isVowelPhone (*next) && ! isFrontVowel (*next) && *next != P::Y)
        names.emplace_back ("Y");
}
} // namespace

std::string writeWord (const std::vector<PhoneToken>& phones)
{
    std::vector<std::string> names;
    for (size_t i = 0; i < phones.size(); ++i)
    {
        const std::optional<P> previous = i > 0 ? std::optional<P> (phones[i - 1].phone) : std::nullopt;
        const std::optional<P> next = i + 1 < phones.size() ? std::optional<P> (phones[i + 1].phone) : std::nullopt;
        mapPhone (phones[i].phone, previous, next, names);
        if (phones[i].stressed) names.emplace_back ("5");
    }
    return join (names);
}

std::optional<std::string> adaptForeign (const std::string& phonemes)
{
    std::string out;
    size_t from = 0;
    while (from < phonemes.size())
    {
        auto to = phonemes.find (' ', from);
        if (to == std::string::npos) to = phonemes.size();
        const auto word = std::string_view (phonemes).substr (from, to - from);
        from = to + 1;
        if (word.empty() || word[0] == '@') continue; // word marks of the foreign text mean nothing here
        auto names = parseNames (word);
        if (! names) return std::nullopt;
        // A word of LX or RX alone before punctuation crashes TalkIt_OSS: use the plain liquids.
        if (std::none_of (names->begin(), names->end(), [] (const std::string& n) { return inventoryVowel (n); }))
            for (auto& n : *names)
            {
                if (n == "LX") n = "L";
                else if (n == "RX") n = "R";
            }
        if (! out.empty()) out += ' ';
        out += join (*names);
    }
    return out;
}

// --- Clitics ------------------------------------------------------------

namespace clitics
{
namespace
{
bool in (std::initializer_list<u16v> list, u16v word)
{
    return std::find (list.begin(), list.end(), word) != list.end();
}
} // namespace

bool isProclitic (u16v w)
{
    return in ({ u"в", u"во", u"без", u"безо", u"до", u"за", u"из", u"изо", u"к", u"ко", u"на", u"над", u"о", u"об",
                 u"обо", u"от", u"ото", u"по", u"под", u"подо", u"при", u"про", u"с", u"со", u"у", u"не", u"ни" }, w);
}
bool isUnstressed (u16v w) { return in ({ u"а", u"и", u"но" }, w); }
bool isEnclitic (u16v w) { return in ({ u"же", u"ж", u"ли", u"ль", u"бы", u"б" }, w); }
bool isHyphenEnclitic (u16v w) { return in ({ u"то", u"либо", u"ка", u"таки", u"де", u"с" }, w); }
} // namespace clitics

// --- PhraseClassifier ---------------------------------------------------

PhraseType classifyPhrase (const std::vector<u16>& words, u16v boundary)
{
    static const std::unordered_set<u16> questionWords {
        u"кто", u"кого", u"кому", u"кем", u"ком", u"что", u"чего", u"чему", u"чем", u"где", u"куда", u"откуда", u"когда",
        u"почему", u"зачем", u"отчего", u"как", u"каков", u"какой", u"какая", u"какое", u"какие", u"какого", u"какую",
        u"каких", u"каким", u"какими", u"сколько", u"скольких", u"чей", u"чья", u"чьё", u"чье", u"чьи", u"который",
        u"которая", u"которое", u"которые", u"докуда", u"насколько",
    };
    if (boundary.empty()) return PhraseType::Open;
    if (boundary == u",") return PhraseType::Continuation;
    if (boundary == u"?")
    {
        if (std::find (words.begin(), words.end(), u"ли") != words.end()) return PhraseType::YesNoQuestion;
        // The question word opens the question, perhaps after a conjunction: "а где", "и как".
        size_t k = 0;
        while (k < words.size() && (words[k] == u"а" || words[k] == u"и" || words[k] == u"но" || words[k] == u"ну")) ++k;
        for (size_t t = k; t < words.size() && t < k + 2; ++t)
            if (questionWords.count (words[t])) return PhraseType::WhQuestion;
        return PhraseType::YesNoQuestion;
    }
    return PhraseType::Statement;
}

const char* softVoiceMark (PhraseType type)
{
    switch (type)
    {
        case PhraseType::Statement: case PhraseType::WhQuestion: return ".";
        case PhraseType::YesNoQuestion: return "?";
        case PhraseType::Continuation: return ",";
        default: return nullptr;
    }
}
} // namespace ruvoice
