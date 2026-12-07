#include "ruvoice/FrontEnd.h"

#include "Dictionaries.h"
#include "Grammar.h"
#include "Phonetics.h"
#include "Text.h"

#include <stdexcept>

namespace ruvoice
{
struct FrontEnd::Data
{
    std::optional<StressLexicon> seed;
    std::optional<CompactStressDictionary> full;
    std::optional<NounLexicon> nouns;
    std::optional<HomographTable> homographs;
    std::optional<SuffixStressModel> predictor;
    std::vector<std::string> loadErrors; // as warnings, in the C# wording
};

namespace
{
template <typename T, typename Make>
void load (std::optional<T>& into, Make make, const char* what, std::vector<std::string>& errors)
{
    try
    {
        make (into);
    }
    catch (const std::exception& e)
    {
        into.reset();
        errors.push_back (std::string (what) + e.what());
    }
}

struct Item
{
    TokenKind kind;
    u16 text;
    int start;
    int length;
    bool afterHyphen;
};

u16 plainOf (const Item& item)
{
    return parseMarked (item.text).letters;
}

/** The stress chain: markup, ё, clitics, the dictionaries, one vowel, the predictor. */
StressedWord resolve (const FrontEnd::Data& d, u16v marked, bool isClitic)
{
    auto parsed = parseMarked (marked);
    if (parsed.stress >= 0) return { parsed.letters, parsed.stress, StressSource::Markup, {} };

    if (const auto yo = parsed.letters.rfind (u'ё'); yo != u16::npos)
        return { parsed.letters, (int) yo, StressSource::Yo, {} };

    if (isClitic) return { parsed.letters, -1, StressSource::Clitic, {} };

    if (d.seed)
        if (auto found = d.seed->find (parsed.letters)) return *found;
    if (d.full)
        if (auto found = d.full->find (parsed.letters)) return *found;

    const int vowels = countVowels (parsed.letters);
    if (vowels == 0) return { parsed.letters, -1, StressSource::None, {} };
    if (vowels == 1)
        for (size_t i = 0; i < parsed.letters.size(); ++i)
            if (isVowel (parsed.letters[i])) return { parsed.letters, (int) i, StressSource::Monosyllable, {} };

    const int stress = d.predictor ? d.predictor->predict (parsed.letters) : predictByRules (parsed.letters);
    return { parsed.letters, stress, StressSource::Predicted, {} };
}

// --- ContextualStress ---------------------------------------------------

constexpr uint16_t singularForms = 0x555, pluralForms = 0xAAA;

uint16_t formsOf (Case c)
{
    return (uint16_t) (NounInfo::bit (c, false) | NounInfo::bit (c, true));
}

bool inList (std::initializer_list<u16v> list, u16v word)
{
    for (const auto w : list)
        if (w == word) return true;
    return false;
}

bool isQuantity (u16v w)
{
    return inList ({ u"много", u"мало", u"немного", u"немало", u"несколько", u"сколько", u"столько", u"нет", u"нету",
                     u"ни", u"полно", u"много-много" }, w);
}
bool isNeutral (u16v w)
{
    return inList ({ u"его", u"её", u"ее", u"их", u"им", u"это", u"что", u"как", u"так", u"уже", u"ещё", u"еще", u"очень" }, w);
}
bool isPluralDeterminer (u16v w)
{
    return inList ({ u"мои", u"твои", u"свои", u"наши", u"ваши", u"эти", u"те", u"все", u"какие", u"такие", u"другие",
                     u"сами", u"одни", u"чьи" }, w);
}
bool isSingularDeterminer (u16v w)
{
    return inList ({ u"мой", u"моя", u"моё", u"мое", u"моей", u"моего", u"моему", u"моим", u"моём", u"мою",
                     u"твой", u"твоя", u"твоё", u"твое", u"твоей", u"твоего", u"твоему", u"твоим", u"твоём", u"твою",
                     u"свой", u"своя", u"своё", u"свое", u"своей", u"своего", u"своему", u"своим", u"своём", u"свою",
                     u"наш", u"наша", u"наше", u"нашей", u"нашего", u"нашему", u"нашим", u"нашем", u"нашу",
                     u"ваш", u"ваша", u"ваше", u"вашей", u"вашего", u"вашему", u"вашим", u"вашем", u"вашу",
                     u"этот", u"эта", u"этой", u"этого", u"этому", u"этим", u"этом", u"эту", u"тот", u"та", u"той", u"того",
                     u"тому", u"тем", u"том", u"ту", u"весь", u"вся", u"всей", u"всего", u"всему", u"всем", u"всём", u"всю",
                     u"один", u"одна", u"одной", u"одного", u"одному", u"одну", u"каждый", u"каждая", u"каждой",
                     u"каждого", u"каждому", u"каждую", u"каждом" }, w);
}
bool endsWithAny (u16v w, std::initializer_list<u16v> endings)
{
    for (const auto e : endings)
        if (endsWith (w, e)) return true;
    return false;
}
bool pluralEnding (u16v w) { return endsWithAny (w, { u"ые", u"ие", u"ых", u"их", u"ыми", u"ими" }); }
bool singularEnding (u16v w)
{
    return endsWithAny (w, { u"ый", u"ий", u"ой", u"ей", u"ая", u"яя", u"ое", u"ее", u"ого", u"его", u"ому", u"ему", u"ую",
                             u"юю", u"ым", u"ом", u"ем" });
}
bool isModifier (u16v w)
{
    return isPluralDeterminer (w) || isSingularDeterminer (w) || (w.size() > 3 && (pluralEnding (w) || singularEnding (w)));
}

uint16_t expectedForms (const std::vector<u16>& words, int index, const NounLexicon* nouns)
{
    // A preposition or quantity word, over at most two modifiers.
    for (int k = index - 1; k >= 0 && k >= index - 3; --k)
    {
        const auto& word = words[(size_t) k];
        if (const auto* cases = governs (word))
        {
            uint16_t m = 0;
            for (const auto c : *cases) m = (uint16_t) (m | formsOf (c));
            return m;
        }
        if (isQuantity (word)) return formsOf (Case::Genitive);
        if (! isModifier (word)) break;
    }
    if (index == 0) return 0;
    const auto& previous = words[(size_t) index - 1];
    if (isNeutral (previous)) return 0;
    if (isPluralDeterminer (previous)) return pluralForms;
    if (isSingularDeterminer (previous)) return singularForms;
    if (previous.size() > 3 && pluralEnding (previous)) return pluralForms;
    if (previous.size() > 3 && singularEnding (previous)) return singularForms;
    if (nouns != nullptr && nouns->find (previous)) return formsOf (Case::Genitive);
    return 0;
}

std::optional<StressedWord> chooseReading (const StressedWord& current, const std::vector<HomographReading>& readings,
                                           uint16_t expected)
{
    if (expected == 0) return std::nullopt;
    std::vector<HomographReading> fitting;
    for (const auto& r : readings)
        if ((r.forms & expected) != 0) fitting.push_back (r);
    if (fitting.empty() || fitting.size() == readings.size()) return std::nullopt;
    for (const auto& r : fitting)
        if (r.reading.stress == current.stress) return std::nullopt;
    const auto chosen = fitting[0].reading;
    auto letters = current.letters;
    // ё the dictionary restored for the other reading goes back to е.
    if (current.stress >= 0 && letters[(size_t) current.stress] == u'ё') letters[(size_t) current.stress] = u'е';
    if (chosen.yo && letters[(size_t) chosen.stress] == u'е') letters[(size_t) chosen.stress] = u'ё';
    return StressedWord { letters, chosen.stress, StressSource::Context, {} };
}

/** The phrase's words, plain, up to and including item `index`; `at` is its position. */
std::vector<u16> plainWords (const std::vector<Item>& items, size_t index, int& at)
{
    std::vector<u16> words;
    for (size_t k = 0; k <= index; ++k)
    {
        if (items[k].kind != TokenKind::Word)
        {
            words.clear(); // a Latin word breaks the context
            continue;
        }
        words.push_back (plainOf (items[k]));
    }
    at = (int) words.size() - 1;
    return words;
}
} // namespace

FrontEnd::FrontEnd (LatinPhonemizer latinWords) : data (std::make_unique<Data>()), latin (std::move (latinWords))
{
    auto& d = *data;
    std::vector<std::string> ignored;
    load (d.seed, [] (auto& into) {
        const auto r = seedLexiconResource();
        into.emplace (fromUtf8 (std::string_view ((const char*) r.data, r.size)), "ru_stress_seed.txt", StressSource::Dictionary);
    }, "", ignored);
    load (d.full, [] (auto& into) { const auto r = stressDictionaryResource(); into.emplace (r.data, r.size); },
          "Словарь ударений недоступен: ", d.loadErrors);
    load (d.nouns, [] (auto& into) { const auto r = nounLexiconResource(); into.emplace (r.data, r.size); },
          "Словарь существительных недоступен: ", d.loadErrors);
    load (d.predictor, [] (auto& into) { const auto r = suffixModelResource(); into.emplace (r.data, r.size); },
          "Модель ударений недоступна: ", d.loadErrors);
    load (d.homographs, [] (auto& into) { const auto r = homographResource(); into.emplace (r.data, r.size); },
          "Таблица омографов недоступна: ", d.loadErrors);
    if (! d.seed)
        throw std::runtime_error ("ru_stress_seed.txt is damaged");
}

FrontEnd::~FrontEnd() = default;

const std::vector<std::string>& FrontEnd::loadErrors() const
{
    return data->loadErrors;
}

Analysis FrontEnd::analyze (const std::string& utf8Text) const
{
    const auto& d = *data;
    const auto text = fromUtf8 (utf8Text);
    Analysis analysis;
    std::vector<u16> sentenceWords;
    std::vector<Item> current;

    const auto analyzePhrase = [&] (const std::vector<Item>& items) {
        std::vector<std::optional<Word>> words (items.size());
        std::vector<std::optional<StressedWord>> stressed (items.size());
        std::vector<bool> proclitic (items.size()), enclitic (items.size());

        // Stress every Cyrillic word, deciding which ones are clitics.
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].kind != TokenKind::Word) continue;
            const auto plain = plainOf (items[i]);
            // A proclitic leans on the next word, hyphenated or not: "в доме", "по-русски", "во-первых".
            const bool nextIsWord = i + 1 < items.size() && items[i + 1].kind == TokenKind::Word;
            const bool prevIsWord = i > 0 && items[i - 1].kind == TokenKind::Word;
            proclitic[i] = nextIsWord && clitics::isProclitic (plain);
            enclitic[i] = prevIsWord && (items[i].afterHyphen ? clitics::isHyphenEnclitic (plain) : clitics::isEnclitic (plain));
            const bool unstressed = proclitic[i] || enclitic[i] || clitics::isUnstressed (plain);
            stressed[i] = resolve (d, items[i].text, unstressed);
            auto& s = *stressed[i];
            if ((s.source == StressSource::Dictionary || s.source == StressSource::Homograph) && d.homographs)
                if (const auto readings = d.homographs->find (s.letters))
                {
                    int at = 0;
                    const auto context = plainWords (items, i, at);
                    if (auto chosen = chooseReading (s, *readings, expectedForms (context, at, d.nouns ? &*d.nouns : nullptr)))
                        stressed[i] = std::move (chosen);
                }
            const auto& r = *stressed[i];
            if (r.source == StressSource::Predicted)
                analysis.warnings.push_back ("Ударение угадано: " + toUtf8 (r.marked()));
            else if (r.source == StressSource::Homograph)
            {
                std::string also;
                for (const auto& alt : r.alternatives) also += (also.empty() ? "" : ", ") + toUtf8 (alt);
                analysis.warnings.push_back ("Омограф: " + toUtf8 (r.marked()) + " (также " + also + ")");
            }
        }

        // Phonetic words: proclitics join the next word, enclitics the previous one.
        std::vector<std::vector<size_t>> groups;
        bool open = false;
        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].kind != TokenKind::Word)
            {
                open = false;
                continue;
            }
            if (open) groups.back().push_back (i);
            else if (enclitic[i] && ! groups.empty() && groups.back().back() == i - 1) groups.back().push_back (i);
            else groups.push_back ({ i });
            open = proclitic[i];
        }

        for (const auto& group : groups)
        {
            std::vector<StressedWord> groupWords;
            for (const auto i : group) groupWords.push_back (*stressed[i]);
            const auto phones = convertToPhones (groupWords);
            for (size_t k = 0; k < group.size(); ++k)
            {
                const auto i = group[k];
                std::vector<PhoneToken> own;
                for (const auto& p : phones)
                    if (p.word == (int) k) own.push_back (p);
                words[i] = Word { items[i].start, items[i].length, toUtf8 (stressed[i]->marked()),
                                  own.empty() ? std::string() : writeWord (own), false };
            }
        }

        for (size_t i = 0; i < items.size(); ++i)
        {
            if (items[i].kind != TokenKind::Latin) continue;
            const auto word = toUtf8 (items[i].text);
            const auto foreign = latin ? latin (word) : std::nullopt;
            const auto adapted = foreign ? adaptForeign (*foreign) : std::nullopt;
            if (! adapted) analysis.warnings.push_back ("Латиница пропущена: " + word);
            words[i] = Word { items[i].start, items[i].length, word, adapted.value_or (""), true };
        }

        Phrase phrase;
        for (auto& w : words)
            if (w) phrase.words.push_back (std::move (*w));
        return phrase;
    };

    const auto closePhrase = [&] (u16v boundary) {
        for (const auto& item : current)
            if (item.kind == TokenKind::Word) sentenceWords.push_back (plainOf (item));
        if (! current.empty())
        {
            const auto type = classifyPhrase (sentenceWords, boundary);
            auto phrase = analyzePhrase (current);
            phrase.mark = softVoiceMark (type);
            analysis.phrases.push_back (std::move (phrase));
        }
        if (boundary != u",") sentenceWords.clear();
        current.clear();
    };

    for (const auto& token : expandNumbers (text, tokenize (text), d.nouns ? &*d.nouns : nullptr))
    {
        switch (token.kind)
        {
            case TokenKind::Number: // never left by the number reader
                break;
            case TokenKind::Symbol:
                current.push_back ({ TokenKind::Word, token.text, token.start, token.length, false });
                break;
            case TokenKind::Boundary:
                closePhrase (token.text);
                break;
            default:
                current.push_back ({ token.kind, token.text, token.start, token.length, token.afterHyphen });
                break;
        }
    }
    closePhrase (u"");
    for (const auto& error : d.loadErrors)
        analysis.warnings.push_back (error);
    return analysis;
}

std::optional<std::string> FrontEnd::textToPhonemes (const std::string& utf8Text, bool wordMarks) const
{
    try
    {
        return analyze (utf8Text).phonemes (wordMarks);
    }
    catch (const std::runtime_error&)
    {
        return std::nullopt;
    }
}

std::string Analysis::phonemes (bool wordMarks) const
{
    std::string text;
    for (const auto& phrase : phrases)
    {
        int written = 0;
        for (const auto& word : phrase.words)
        {
            if (word.phonemes.empty()) continue;
            text += ' ';
            if (wordMarks) text += "@w" + std::to_string (word.start) + ' ';
            text += word.phonemes;
            ++written;
        }
        if (written > 0 && phrase.mark != nullptr) text += phrase.mark;
    }
    return text;
}

std::string Analysis::stressedText() const
{
    std::string text;
    for (size_t p = 0; p < phrases.size(); ++p)
    {
        if (p > 0) text += ' ';
        for (size_t w = 0; w < phrases[p].words.size(); ++w)
        {
            if (w > 0) text += ' ';
            text += phrases[p].words[w].spelling;
        }
        if (phrases[p].mark != nullptr) text += phrases[p].mark;
    }
    return text;
}
} // namespace ruvoice
