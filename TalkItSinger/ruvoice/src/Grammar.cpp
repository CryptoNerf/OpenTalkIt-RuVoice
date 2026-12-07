#include "Grammar.h"

#include <algorithm>
#include <array>
#include <unordered_map>
#include <unordered_set>

namespace ruvoice
{
namespace
{
using Words = std::vector<u16>;
using WordSet = std::unordered_set<u16>;

bool in (const WordSet& set, u16v word)
{
    return set.find (u16 (word)) != set.end();
}

template <typename T>
bool has (const std::vector<T>& list, const T& value)
{
    return std::find (list.begin(), list.end(), value) != list.end();
}

void append (Words& to, const Words& from)
{
    to.insert (to.end(), from.begin(), from.end());
}

long long parseLong (u16v digits)
{
    long long value = 0;
    for (const auto c : digits)
        value = value * 10 + (c - u'0');
    return value;
}
} // namespace

// --- Prepositions -------------------------------------------------------

namespace
{
const std::unordered_map<u16, std::vector<Case>>& prepositionMap()
{
    static const auto map = [] {
        std::unordered_map<u16, std::vector<Case>> m;
        for (const u16 p : { u"в", u"во", u"на" }) m[p] = { Case::Prepositional, Case::Accusative };
        for (const u16 p : { u"о", u"об", u"обо", u"при" }) m[p] = { Case::Prepositional };
        for (const u16 p : { u"к", u"ко", u"благодаря", u"согласно", u"навстречу", u"вопреки" }) m[p] = { Case::Dative };
        m[u"по"] = { Case::Dative, Case::Accusative };
        for (const u16 p : { u"с", u"со" }) m[p] = { Case::Genitive, Case::Instrumental, Case::Accusative };
        for (const u16 p : { u"за", u"под", u"подо" }) m[p] = { Case::Accusative, Case::Instrumental };
        for (const u16 p : { u"над", u"надо", u"перед", u"передо", u"между" }) m[p] = { Case::Instrumental };
        for (const u16 p : { u"про", u"через", u"сквозь", u"спустя" }) m[p] = { Case::Accusative };
        for (const u16 p : { u"из", u"изо", u"до", u"от", u"ото", u"у", u"без", u"безо", u"для", u"около", u"после",
                             u"кроме", u"вместо", u"возле", u"среди", u"против", u"вокруг", u"мимо", u"ради", u"свыше",
                             u"более", u"менее", u"больше", u"меньше", u"нет", u"порядка", u"старше", u"младше",
                             u"выше", u"ниже", u"дороже", u"дешевле" })
            m[p] = { Case::Genitive };
        return m;
    }();
    return map;
}
} // namespace

const std::vector<Case>* governs (u16v word)
{
    const auto& map = prepositionMap();
    const auto it = map.find (u16 (word));
    return it == map.end() ? nullptr : &it->second;
}

// --- Numerals -----------------------------------------------------------

namespace numerals
{
namespace
{
using Row = std::array<const char16_t*, 6>;

const Row oneForms[] = {
    { u"один", u"одного", u"одному", u"один", u"одним", u"одном" },
    { u"одна", u"одной", u"одной", u"одну", u"одной", u"одной" },
    { u"одно", u"одного", u"одному", u"одно", u"одним", u"одном" },
};
const Row smallForms[] = {
    { u"два", u"двух", u"двум", u"два", u"двумя", u"двух" },
    { u"три", u"трёх", u"трём", u"три", u"тремя", u"трёх" },
    { u"четыре", u"четырёх", u"четырём", u"четыре", u"четырьмя", u"четырёх" },
};
const char16_t* const simple[] = {
    u"пять", u"шесть", u"семь", u"восемь", u"девять", u"десять", u"одиннадцать", u"двенадцать", u"тринадцать",
    u"четырнадцать", u"пятнадцать", u"шестнадцать", u"семнадцать", u"восемнадцать", u"девятнадцать", u"двадцать",
};
const Row tensForms[] = {
    { u"двадцать", u"двадцати", u"двадцати", u"двадцать", u"двадцатью", u"двадцати" },
    { u"тридцать", u"тридцати", u"тридцати", u"тридцать", u"тридцатью", u"тридцати" },
    { u"сорок", u"сорока", u"сорока", u"сорок", u"сорока", u"сорока" },
    { u"пятьдесят", u"пятидесяти", u"пятидесяти", u"пятьдесят", u"пятьюдесятью", u"пятидесяти" },
    { u"шестьдесят", u"шестидесяти", u"шестидесяти", u"шестьдесят", u"шестьюдесятью", u"шестидесяти" },
    { u"семьдесят", u"семидесяти", u"семидесяти", u"семьдесят", u"семьюдесятью", u"семидесяти" },
    { u"восемьдесят", u"восьмидесяти", u"восьмидесяти", u"восемьдесят", u"восемьюдесятью", u"восьмидесяти" },
    { u"девяносто", u"девяноста", u"девяноста", u"девяносто", u"девяноста", u"девяноста" },
};
const Row hundredsForms[] = {
    { u"сто", u"ста", u"ста", u"сто", u"ста", u"ста" },
    { u"двести", u"двухсот", u"двумстам", u"двести", u"двумястами", u"двухстах" },
    { u"триста", u"трёхсот", u"трёмстам", u"триста", u"тремястами", u"трёхстах" },
    { u"четыреста", u"четырёхсот", u"четырёмстам", u"четыреста", u"четырьмястами", u"четырёхстах" },
    { u"пятьсот", u"пятисот", u"пятистам", u"пятьсот", u"пятьюстами", u"пятистах" },
    { u"шестьсот", u"шестисот", u"шестистам", u"шестьсот", u"шестьюстами", u"шестистах" },
    { u"семьсот", u"семисот", u"семистам", u"семьсот", u"семьюстами", u"семистах" },
    { u"восемьсот", u"восьмисот", u"восьмистам", u"восемьсот", u"восемьюстами", u"восьмистах" },
    { u"девятьсот", u"девятисот", u"девятистам", u"девятьсот", u"девятьюстами", u"девятистах" },
};
const Row zeroForms { u"ноль", u"ноля", u"нолю", u"ноль", u"нолём", u"ноле" };

struct Scale
{
    long long size;
    bool feminine;
    Row singular, plural;
    const char16_t* ordinalStem;
};
const Scale scales[] = {
    { 1'000'000'000, false,
      { u"миллиард", u"миллиарда", u"миллиарду", u"миллиард", u"миллиардом", u"миллиарде" },
      { u"миллиарды", u"миллиардов", u"миллиардам", u"миллиарды", u"миллиардами", u"миллиардах" }, u"миллиардн" },
    { 1'000'000, false,
      { u"миллион", u"миллиона", u"миллиону", u"миллион", u"миллионом", u"миллионе" },
      { u"миллионы", u"миллионов", u"миллионам", u"миллионы", u"миллионами", u"миллионах" }, u"миллионн" },
    { 1'000, true,
      { u"тысяча", u"тысячи", u"тысяче", u"тысячу", u"тысячей", u"тысяче" },
      { u"тысячи", u"тысяч", u"тысячам", u"тысячи", u"тысячами", u"тысячах" }, u"тысячн" },
};

int idx (Case c) { return (int) c; }
bool nomOrAcc (Case c) { return c == Case::Nominative || c == Case::Accusative; }

u16 scaleWord (const Scale& scale, long long count, Case c)
{
    const auto p = pluralityOf (count);
    if (p == Plurality::One) return scale.singular[(size_t) idx (c)];
    if (nomOrAcc (c) && p == Plurality::Few) return scale.singular[(size_t) idx (Case::Genitive)];
    if (nomOrAcc (c) && p == Plurality::Many) return scale.plural[(size_t) idx (Case::Genitive)];
    return scale.plural[(size_t) idx (c)];
}

/** пять → пяти, пятью; восемь → восьми, восемью; двадцать → двадцати. */
u16 simpleForm (u16v nominative, Case c)
{
    if (nomOrAcc (c)) return u16 (nominative);
    const u16 stem (nominative.substr (0, nominative.size() - 1)); // drop ь
    if (nominative == u"восемь") return c == Case::Instrumental ? u"восемью" : u"восьми";
    return c == Case::Instrumental ? stem + u"ью" : stem + u"и";
}

void belowThousand (Words& words, int n, Case c, Gender gender, bool animate, bool bareOne)
{
    if (bareOne && n == 1) return;
    const auto ci = (size_t) idx (c);
    if (n >= 100) words.push_back (hundredsForms[n / 100 - 1][ci]);
    n %= 100;
    if (n >= 20)
    {
        words.push_back (tensForms[n / 10 - 2][ci]);
        n %= 10;
    }
    if (n == 0) return;
    if (n == 1)
    {
        u16 form = oneForms[(int) gender][ci];
        if (c == Case::Accusative && animate && gender != Gender::Feminine)
            form = oneForms[(int) gender][(size_t) idx (Case::Genitive)];
        words.push_back (form);
    }
    else if (n <= 4)
    {
        u16 form = smallForms[n - 2][ci];
        if (n == 2 && gender == Gender::Feminine && nomOrAcc (c)) form = u"две";
        if (c == Case::Accusative && animate) form = smallForms[n - 2][(size_t) idx (Case::Genitive)];
        words.push_back (form);
    }
    else
        words.push_back (simpleForm (simple[n - 5], c));
}

// Ordinals.
const char16_t* const unitStems[] = { u"", u"перв", u"втор", u"трет", u"четвёрт", u"пят", u"шест", u"седьм", u"восьм", u"девят" };
const char16_t* const teenStems[] = { u"десят", u"одиннадцат", u"двенадцат", u"тринадцат", u"четырнадцат", u"пятнадцат",
                                      u"шестнадцат", u"семнадцат", u"восемнадцат", u"девятнадцат" };
const char16_t* const tenStems[] = { u"", u"", u"двадцат", u"тридцат", u"сороков", u"пятидесят", u"шестидесят",
                                     u"семидесят", u"восьмидесят", u"девяност" };
const char16_t* const hundredStems[] = { u"", u"сот", u"двухсот", u"трёхсот", u"четырёхсот", u"пятисот", u"шестисот",
                                         u"семисот", u"восьмисот", u"девятисот" };

bool endStressed (u16v stem)
{
    return stem == u"втор" || stem == u"шест" || stem == u"седьм" || stem == u"восьм" || stem == u"сороков";
}

const Row hardEndings[] = {
    { u"ый", u"ого", u"ому", u"ый", u"ым", u"ом" },
    { u"ая", u"ой", u"ой", u"ую", u"ой", u"ой" },
    { u"ое", u"ого", u"ому", u"ое", u"ым", u"ом" },
    { u"ые", u"ых", u"ым", u"ые", u"ыми", u"ых" },
};
const Row thirdForms[] = {
    { u"третий", u"третьего", u"третьему", u"третий", u"третьим", u"третьем" },
    { u"третья", u"третьей", u"третьей", u"третью", u"третьей", u"третьей" },
    { u"третье", u"третьего", u"третьему", u"третье", u"третьим", u"третьем" },
    { u"третьи", u"третьих", u"третьим", u"третьи", u"третьими", u"третьих" },
};

int genderIndex (std::optional<Gender> g) { return g ? (int) *g : 3; }

u16 adjective (u16v stem, Case c, std::optional<Gender> gender, bool animate, bool stressedEnd)
{
    const int g = genderIndex (gender);
    const int ci = c == Case::Accusative && animate && (g == 0 || g == 3) ? idx (Case::Genitive) : idx (c);
    u16 ending = hardEndings[g][(size_t) ci];
    if (stressedEnd && g == 0 && (ci == 0 || ci == 3)) ending = u"ой";
    return u16 (stem) + ending;
}

u16 third (Case c, std::optional<Gender> gender, bool animate)
{
    const int g = genderIndex (gender);
    if (c == Case::Accusative && animate && (g == 0 || g == 3)) return thirdForms[g][(size_t) idx (Case::Genitive)];
    return thirdForms[g][(size_t) idx (c)];
}

u16 unitOrdinal (int unit, Case c, std::optional<Gender> gender, bool animate)
{
    return unit == 3 ? third (c, gender, animate) : adjective (unitStems[unit], c, gender, animate, endStressed (unitStems[unit]));
}

/** The count in a fused ordinal: 2 → "двух" (двухтысячный), 100 → "сто", 21 → "двадцатиодно". */
u16 fusedPrefix (int count)
{
    if (count == 1) return u"";
    if (count == 100) return u"сто";
    Words parts;
    belowThousand (parts, count, Case::Genitive, Gender::Masculine, false, false);
    if (count % 10 == 1 && count % 100 != 11) parts.back() = u"одно";
    u16 out;
    for (const auto& p : parts) out += p;
    return out;
}
} // namespace

Plurality pluralityOf (long long n)
{
    n = n < 0 ? -n : n;
    const auto lastTwo = n % 100;
    if (lastTwo >= 11 && lastTwo <= 14) return Plurality::Many;
    const auto last = n % 10;
    return last == 1 ? Plurality::One : (last >= 2 && last <= 4) ? Plurality::Few : Plurality::Many;
}

Words cardinal (long long n, Case c, Gender gender, bool animate)
{
    Words words;
    if (n < 0)
    {
        words.push_back (u"минус");
        n = -n;
    }
    if (n == 0)
    {
        words.push_back (nomOrAcc (c) ? u"ноль" : zeroForms[(size_t) idx (c)]);
        return words;
    }
    // Animate accusative: 1 always, 2–4 only on their own (22 студента stays "двадцать два").
    const bool animateAccusative = c == Case::Accusative && animate && ((n % 10 == 1 && n % 100 != 11) || (n >= 2 && n <= 4));
    for (const auto& scale : scales)
    {
        const auto count = n / scale.size % 1000;
        if (count == 0) continue;
        // A bare "тысяча", "миллион" in the nominative: nobody says "одна тысяча" for 1000.
        if (count != 1 || ! nomOrAcc (c))
            belowThousand (words, (int) count, c, scale.feminine ? Gender::Feminine : Gender::Masculine, false, count == 1);
        words.push_back (scaleWord (scale, count, c));
    }
    const int rest = (int) (n % 1000);
    if (rest > 0) belowThousand (words, rest, c, gender, animateAccusative, false);
    return words;
}

Words ordinal (long long n, Case c, std::optional<Gender> gender, bool animate)
{
    if (n <= 0)
        return n == 0 ? Words { adjective (u"нулев", c, gender, animate, true) } : cardinal (n, c, gender.value_or (Gender::Masculine));
    Words words;
    const int low = (int) (n % 1000);
    if (low != 0)
    {
        if (n >= 1000) append (words, cardinal (n - low));
        const int hundreds = low / 100 * 100;
        const int rest = low % 100;
        if (rest == 0)
        {
            words.push_back (adjective (hundredStems[hundreds / 100], c, gender, animate, false));
            return words;
        }
        if (hundreds > 0) words.push_back (hundredsForms[hundreds / 100 - 1][0]);
        if (rest < 10) words.push_back (unitOrdinal (rest, c, gender, animate));
        else if (rest < 20) words.push_back (adjective (teenStems[rest - 10], c, gender, animate, false));
        else if (rest % 10 == 0) words.push_back (adjective (tenStems[rest / 10], c, gender, animate, endStressed (tenStems[rest / 10])));
        else
        {
            words.push_back (tensForms[rest / 10 - 2][0]);
            words.push_back (unitOrdinal (rest % 10, c, gender, animate));
        }
        return words;
    }
    // Round thousands, millions, billions: the count fuses with the scale.
    for (int s = 2; s >= 0; --s)
    {
        const auto& scale = scales[s];
        const auto count = n / scale.size % 1000;
        if (count == 0) continue;
        const auto higher = n - n % (scale.size * 1000);
        if (higher > 0) append (words, cardinal (higher));
        words.push_back (adjective (fusedPrefix ((int) count) + scale.ordinalStem, c, gender, animate, false));
        return words;
    }
    return words;
}
} // namespace numerals

// --- NumberReader -------------------------------------------------------

namespace
{
using namespace numerals;

const std::vector<Case> allCases { Case::Nominative, Case::Accusative, Case::Genitive, Case::Dative, Case::Instrumental,
                                   Case::Prepositional };

const WordSet& stopWords()
{
    static const auto set = [] {
        WordSet s;
        for (const auto& [p, cases] : prepositionMap()) s.insert (p);
        for (const u16 w : { u"и", u"или", u"а", u"но", u"что", u"чтобы", u"как", u"когда", u"если", u"то", u"же", u"ли",
                             u"не", u"ни" })
            s.insert (w);
        return s;
    }();
    return set;
}

const Words months { u"января", u"февраля", u"марта", u"апреля", u"мая", u"июня", u"июля", u"августа", u"сентября",
                     u"октября", u"ноября", u"декабря" };

int monthIndex (u16v word)
{
    for (size_t i = 0; i < months.size(); ++i)
        if (months[i] == word) return (int) i;
    return -1;
}

const WordSet yearForms { u"год", u"года", u"году", u"годом", u"годе", u"годы", u"годов", u"годам", u"годами", u"годах" };

const WordSet& ordinalNouns()
{
    static const auto set = [] {
        WordSet s;
        const std::pair<u16, u16> lemmas[] = {
            { u"век", u"а у ом е" }, { u"класс", u"а у ом е" }, { u"этаж", u"а у ом е" }, { u"курс", u"а у ом е" },
            { u"квартал", u"а у ом е" }, { u"раунд", u"а у ом е" }, { u"сезон", u"а у ом е" }, { u"тур", u"а у ом е" },
            { u"съезд", u"а у ом е" }, { u"семестр", u"а у ом е" }, { u"том", u"а у ом е" }, { u"выпуск", u"а у ом е" },
            { u"тайм", u"а у ом е" }, { u"уровень", u"" }, { u"уровн", u"я ю ем е" }, { u"глав", u"а ы е у ой" },
            { u"квартир", u"а ы е у ой" }, { u"палат", u"а ы е у ой" }, { u"серия", u"" }, { u"сери", u"и ю ей" },
            { u"мест", u"о е у ом" }, { u"поколение", u"" }, { u"поколени", u"я ю ем и" }, { u"столетие", u"" },
            { u"столети", u"я ю ем и" },
        };
        const WordSet bare { u"век", u"класс", u"этаж", u"курс", u"квартал", u"раунд", u"сезон", u"тур", u"съезд",
                             u"семестр", u"том", u"выпуск", u"тайм" };
        for (const auto& [stem, endings] : lemmas)
        {
            if (endings.empty()) s.insert (stem);
            else
            {
                size_t from = 0;
                while (from <= endings.size())
                {
                    auto to = endings.find (u' ', from);
                    if (to == u16::npos) to = endings.size();
                    s.insert (stem + endings.substr (from, to - from));
                    from = to + 1;
                }
            }
            if (in (bare, stem)) s.insert (stem);
        }
        return s;
    }();
    return set;
}

const WordSet nominativeDateCues { u"сегодня", u"завтра", u"вчера", u"послезавтра", u"позавчера", u"было", u"будет",
                                   u"был", u"была", u"это", u"наступило", u"наступит" };

struct Measure
{
    Row singular, plural;
    Gender gender;
};
const Measure percent { { u"процент", u"процента", u"проценту", u"процент", u"процентом", u"проценте" },
                        { u"процентов", u"процентов", u"процентам", u"процентов", u"процентами", u"процентах" }, Gender::Masculine };
const Measure dollar { { u"доллар", u"доллара", u"доллару", u"доллар", u"долларом", u"долларе" },
                       { u"долларов", u"долларов", u"долларам", u"долларов", u"долларами", u"долларах" }, Gender::Masculine };
const Measure ruble { { u"рубль", u"рубля", u"рублю", u"рубль", u"рублём", u"рубле" },
                      { u"рублей", u"рублей", u"рублям", u"рублей", u"рублями", u"рублях" }, Gender::Masculine };
const Measure euro { { u"евро", u"евро", u"евро", u"евро", u"евро", u"евро" },
                     { u"евро", u"евро", u"евро", u"евро", u"евро", u"евро" }, Gender::Masculine };

const Measure* measureFor (char16_t symbol)
{
    switch (symbol)
    {
        case u'%': return &percent;
        case u'$': return &dollar;
        case u'₽': return &ruble;
        case u'€': return &euro;
        default: return nullptr;
    }
}

u16 measureWord (const Measure& measure, long long n, Case c)
{
    const auto p = pluralityOf (n);
    if (p == Plurality::One) return measure.singular[(size_t) c];
    if ((c == Case::Nominative || c == Case::Accusative) && p == Plurality::Few) return measure.singular[(size_t) Case::Genitive];
    if ((c == Case::Nominative || c == Case::Accusative) && p == Plurality::Many) return measure.plural[(size_t) Case::Genitive];
    return measure.plural[(size_t) c];
}

// What a written ordinal ending ("-й", "-го", "-х") can mean.
struct Option
{
    Case c;
    std::optional<Gender> gender; // nullopt: plural
};

const std::unordered_map<u16, std::vector<Option>>& suffixMap()
{
    static const auto map = [] {
        constexpr auto m = Gender::Masculine;
        constexpr auto f = Gender::Feminine;
        constexpr auto n = Gender::Neuter;
        const std::optional<Gender> pl;
        std::unordered_map<u16, std::vector<Option>> map;
        const auto add = [&map] (std::initializer_list<u16> endings, std::vector<Option> options) {
            for (const auto& e : endings) map[e] = options;
        };
        add ({ u"ый", u"ий" }, { { Case::Nominative, m }, { Case::Accusative, m } });
        add ({ u"й" }, { { Case::Nominative, m }, { Case::Accusative, m }, { Case::Genitive, f }, { Case::Dative, f },
                         { Case::Instrumental, f }, { Case::Prepositional, f } });
        add ({ u"ой" }, { { Case::Nominative, m }, { Case::Genitive, f }, { Case::Dative, f }, { Case::Instrumental, f },
                          { Case::Prepositional, f } });
        add ({ u"ей" }, { { Case::Genitive, f }, { Case::Dative, f }, { Case::Instrumental, f }, { Case::Prepositional, f } });
        add ({ u"го", u"ого", u"его" }, { { Case::Genitive, m }, { Case::Genitive, n }, { Case::Accusative, m } });
        add ({ u"му", u"ому", u"ему" }, { { Case::Dative, m }, { Case::Dative, n } });
        add ({ u"м", u"ым", u"им" }, { { Case::Prepositional, m }, { Case::Prepositional, n }, { Case::Instrumental, m },
                                       { Case::Instrumental, n }, { Case::Dative, pl } });
        add ({ u"ом", u"ем" }, { { Case::Prepositional, m }, { Case::Prepositional, n } });
        add ({ u"я", u"ая", u"яя" }, { { Case::Nominative, f } });
        add ({ u"ю", u"ую", u"юю" }, { { Case::Accusative, f } });
        add ({ u"е", u"ое", u"ее" }, { { Case::Nominative, n }, { Case::Accusative, n }, { Case::Nominative, pl },
                                       { Case::Accusative, pl } });
        add ({ u"ые", u"ие" }, { { Case::Nominative, pl }, { Case::Accusative, pl } });
        add ({ u"х", u"ых", u"их" }, { { Case::Prepositional, pl }, { Case::Genitive, pl }, { Case::Accusative, pl } });
        add ({ u"ми", u"ыми", u"ими" }, { { Case::Instrumental, pl } });
        return map;
    }();
    return map;
}

bool isSuffix (u16v text)
{
    return suffixMap().count (u16 (text)) > 0 || text == u"ти";
}

/** Endings that make a cardinal, not an ordinal: "5-ти" → пяти, "2-х" → двух. */
std::optional<Case> cardinalCase (u16v suffix, long long n)
{
    if (suffix == u"ти") return Case::Genitive;
    if (suffix == u"х" && n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 10 || n % 100 > 20) && n < 100) return Case::Genitive;
    return std::nullopt;
}

class Reader
{
public:
    Reader (u16v t, const std::vector<Token>& tk, const NounLexicon* n) : text (t), tokens (tk), nouns (n) {}

    std::vector<Token> expand()
    {
        std::vector<Token> output;
        output.reserve (tokens.size() + 8);
        for (size_t i = 0; i < tokens.size(); ++i)
        {
            const auto& token = tokens[i];
            if (token.kind != TokenKind::Number)
            {
                // A currency sign before a number belongs to it ("$5"); it is read after.
                if (token.kind == TokenKind::Symbol && measureFor (text[(size_t) token.start]) != nullptr
                    && text[(size_t) token.start] != u'%' && i + 1 < tokens.size()
                    && tokens[i + 1].kind == TokenKind::Number && tokens[i + 1].start == token.start + 1)
                    continue;
                output.push_back (token);
                continue;
            }
            i = readNumber (i, output);
        }
        return output;
    }

private:
    const Token* next (size_t j) const { return j < tokens.size() ? &tokens[j] : nullptr; }
    static bool adjacent (const Token& a, const Token* b) { return b != nullptr && b->start == a.start + a.length; }
    bool separator (const Token& a, const Token* b, u16v chars) const
    {
        return b != nullptr && b->kind == TokenKind::Boundary && adjacent (a, b) && contains (chars, text[(size_t) b->start])
            && b->length == 1;
    }
    static u16 plain (const Token& token) { return parseMarked (token.text).letters; }
    std::optional<NounInfo> findNoun (u16v word) const { return nouns ? nouns->find (word) : std::nullopt; }

    size_t readNumber (size_t i, std::vector<Token>& output)
    {
        const auto& first = tokens[i];
        int start = first.start;
        size_t last = i;
        u16 digits = first.text;

        // Date dd.mm.yyyy (or yy).
        if (first.text.size() <= 2 && separator (first, next (i + 1), u".") && next (i + 2) != nullptr
            && next (i + 2)->kind == TokenKind::Number && adjacent (*next (i + 1), next (i + 2))
            && next (i + 2)->text.size() <= 2 && separator (*next (i + 2), next (i + 3), u".") && next (i + 4) != nullptr
            && next (i + 4)->kind == TokenKind::Number && adjacent (*next (i + 3), next (i + 4))
            && (next (i + 4)->text.size() == 2 || next (i + 4)->text.size() == 4))
        {
            const auto& month = *next (i + 2);
            const auto& year = *next (i + 4);
            const auto day = parseLong (first.text), m = parseLong (month.text);
            if (day >= 1 && day <= 31 && m >= 1 && m <= 12)
            {
                auto y = parseLong (year.text);
                if (year.text.size() == 2) y += y <= 30 ? 2000 : 1900;
                Words words;
                const auto dateCase = this->dateCase (previousWord (output), sentenceStart (output), true);
                append (words, ordinal (day, dateCase, Gender::Neuter));
                words.push_back (months[(size_t) m - 1]);
                append (words, ordinal (y, Case::Genitive));
                const auto* yearWord = next (i + 5);
                if (! (yearWord != nullptr && yearWord->kind == TokenKind::Word && in (yearForms, plain (*yearWord))))
                    words.push_back (u"года");
                emit (output, words, start, year.start + year.length - start);
                return i + 4;
            }
        }

        // Time hh:mm.
        if (first.text.size() <= 2 && separator (first, next (i + 1), u":") && next (i + 2) != nullptr
            && next (i + 2)->kind == TokenKind::Number && adjacent (*next (i + 1), next (i + 2))
            && next (i + 2)->text.size() == 2 && parseLong (first.text) <= 24 && parseLong (next (i + 2)->text) <= 59)
        {
            const auto& minutes = *next (i + 2);
            auto words = cardinal (parseLong (first.text));
            const auto m = parseLong (minutes.text);
            if (m == 0) { words.push_back (u"ноль"); words.push_back (u"ноль"); }
            else
            {
                if (m < 10) words.push_back (u"ноль");
                append (words, cardinal (m));
            }
            emit (output, words, start, minutes.start + minutes.length - start);
            return i + 2;
        }

        // Thousands groups: "10 000", "1 250 000".
        while (first.text.size() <= 3 && next (last + 1) != nullptr && next (last + 1)->kind == TokenKind::Number
               && next (last + 1)->text.size() == 3
               && next (last + 1)->start == tokens[last].start + tokens[last].length + 1)
        {
            const auto sep = text[(size_t) next (last + 1)->start - 1];
            if (! (sep == u' ' || sep == 0xA0 || sep == 0x202F || sep == 0x2009))
                break;
            digits += next (last + 1)->text;
            ++last;
        }

        // Decimal: "3,5", "2.75".
        std::optional<u16> fraction;
        if (last == i && separator (first, next (i + 1), u",.") && next (i + 2) != nullptr
            && next (i + 2)->kind == TokenKind::Number && adjacent (*next (i + 1), next (i + 2)) && next (i + 2)->text.size() <= 6)
        {
            fraction = next (i + 2)->text;
            last = i + 2;
        }

        int end = tokens[last].start + tokens[last].length;

        // A minus written before the number: "-5", "−5".
        const bool negative = start > 0 && (text[(size_t) start - 1] == u'-' || text[(size_t) start - 1] == u'−')
                           && (start == 1 || ! isLetterOrDigit (text[(size_t) start - 2]));
        if (negative && ! output.empty() && output.back().kind == TokenKind::Boundary && output.back().start == start - 1)
            output.pop_back();
        if (negative) --start;

        // Ordinal suffix: "5-й", "90-х", "1-го".
        std::optional<u16> suffix;
        if (! fraction && next (last + 1) != nullptr && next (last + 1)->kind == TokenKind::Word
            && next (last + 1)->start == end + 1)
        {
            const auto c = text[(size_t) end];
            const auto& word = *next (last + 1);
            if ((c == u'-' || c == u'‐' || c == u'‑') && isSuffix (plain (word)))
            {
                suffix = plain (word);
                ++last;
                end = word.start + word.length;
            }
        }

        // A measure sign after it ("5%", "5 %") or before it ("$5").
        const Measure* measure = nullptr;
        if (const auto* sign = next (last + 1); sign != nullptr && sign->kind == TokenKind::Symbol
            && measureFor (text[(size_t) sign->start]) != nullptr && sign->start - end <= 1)
        {
            measure = measureFor (text[(size_t) sign->start]);
            ++last;
            end = sign->start + sign->length;
        }
        else if (start > 0 && measureFor (text[(size_t) start - 1]) != nullptr && text[(size_t) start - 1] != u'%')
        {
            measure = measureFor (text[(size_t) start - 1]);
            --start;
        }

        const auto previous = previousWord (output);
        const auto following = nextWords (last + 1);
        Words spoken;
        if (digits.size() > 12 || (digits.size() > 1 && digits[0] == u'0' && ! fraction))
        {
            for (const auto d : digits)
                spoken.push_back (d == u'0' ? u16 (u"ноль") : cardinal (d - u'0')[0]);
        }
        else
        {
            const auto n = parseLong (digits) * (negative ? -1 : 1);
            spoken = fraction ? decimal (n, *fraction, measure)
                              : read (n, previous, following, suffix, measure, sentenceStart (output),
                                      phraseEndsAfter (last + 1), yearRangeFollows (last + 1));
        }
        emit (output, spoken, start, end - start);
        return last;
    }

    Words read (long long n, const std::optional<u16>& previous, const Words& following, const std::optional<u16>& suffix,
                const Measure* measure, bool atSentenceStart, bool phraseEndsAfterNext, bool yearRangeStart) const
    {
        const auto* governed = previous ? governs (*previous) : nullptr;
        const auto& candidates = governed != nullptr ? *governed : allCases;
        const auto plurality = pluralityOf (n);
        const auto nounless = [&] { return governed == nullptr ? Case::Nominative : nounlessCase (*governed, plurality); };

        // The first year of a range: "с 2010 по 2020 год" → с две тысячи десятого.
        if (yearRangeStart && n >= 1000 && n <= 2999)
            return ordinal (n, nounless());

        if (measure != nullptr)
        {
            const auto c = nounless();
            auto words = cardinal (n, c, measure->gender);
            words.push_back (measureWord (*measure, n, c));
            return words;
        }

        // Ordinal by written suffix.
        if (suffix)
        {
            if (const auto cc = cardinalCase (*suffix, n))
                return cardinal (n, *cc);
            const auto noun = firstNoun (following);
            const auto& options = suffixMap().at (*suffix);
            const Option* chosen = nullptr;
            for (const auto& o : options)
                if (has (candidates, o.c) && agrees (o, noun)) { chosen = &o; break; }
            if (chosen == nullptr)
                for (const auto& o : options)
                    if (agrees (o, noun)) { chosen = &o; break; }
            if (chosen == nullptr)
                for (const auto& o : options)
                    if (has (candidates, o.c)) { chosen = &o; break; }
            if (chosen == nullptr) chosen = &options[0];
            return ordinal (n, chosen->c, chosen->gender);
        }

        const std::optional<u16> nextWord = following.empty() ? std::nullopt : std::optional<u16> (following[0]);

        // Dates: "5 мая".
        if (nextWord && monthIndex (*nextWord) >= 0 && n >= 1 && n <= 31)
            return ordinal (n, dateCase (previous, atSentenceStart, phraseEndsAfterNext), Gender::Neuter);

        // A year after a month: "5 мая 2024" (года may be left out).
        if (previous && monthIndex (*previous) >= 0 && n >= 1000 && n <= 2999)
        {
            auto words = ordinal (n, Case::Genitive);
            if (! nextWord || ! in (yearForms, *nextWord)) words.push_back (u"года");
            return words;
        }

        // Years: "в 1996 году", "1990 год", "с 2000 года".
        if (nextWord && in (yearForms, *nextWord) && n >= 1000 && n <= 2999)
            if (const auto year = findNoun (*nextWord))
            {
                auto c = Case::Nominative;
                for (const auto candidate : candidates)
                    if (year->has (candidate, false) || year->has (candidate, true)) { c = candidate; break; }
                if (*nextWord == u"году")
                    c = governed != nullptr && has (*governed, Case::Prepositional) ? Case::Prepositional : Case::Dative;
                return ordinal (n, c);
            }

        // Cardinal agreeing with the best-fitting noun among the next words.
        std::optional<std::pair<Case, NounInfo>> best;
        int bestRank = 1 << 30;
        std::optional<NounInfo> firstFound;
        for (const auto& word : following)
        {
            const auto noun = findNoun (word);
            if (! noun) continue;
            if (! firstFound) firstFound = noun;
            for (int rank = 0; rank < (int) candidates.size() && rank < bestRank; ++rank)
            {
                if (! fits (n, candidates[(size_t) rank], *noun)) continue;
                best = std::make_pair (candidates[(size_t) rank], *noun);
                bestRank = rank;
                break;
            }
        }
        if (best)
        {
            const bool ordinalNoun = std::any_of (following.begin(), following.end(),
                                                  [] (const u16& w) { return in (ordinalNouns(), w); });
            if (plurality == Plurality::One && ordinalNoun)
                return ordinal (n, best->first, best->second.gender(), best->second.isAnimate());
            return cardinal (n, best->first, best->second.gender(), best->second.isAnimate());
        }

        // A singular noun no cardinal can govern: an ordinal ("на 3 этаже", "5 класс").
        if (firstFound && n > 0 && n < 1'000'000)
            for (const auto c : candidates)
                if (firstFound->has (c, false) && ! firstFound->pluralOnly())
                    return ordinal (n, c, firstFound->gender(), firstFound->isAnimate());

        if (firstFound)
            return cardinal (n, nounless(), firstFound->gender());
        return cardinal (n, nounless());
    }

    static bool fits (long long n, Case c, const NounInfo& noun)
    {
        const auto p = pluralityOf (n);
        const bool nomAcc = c == Case::Nominative || c == Case::Accusative;
        if (p == Plurality::One) return noun.has (c, false);
        if (p == Plurality::Few && nomAcc) return noun.has (Case::Genitive, false);
        if (nomAcc) return noun.has (Case::Genitive, true);
        return noun.has (c, true);
    }

    /** The case for a number with no noun after it: "в 5" (time) → accusative, "по 1" → dative. */
    static Case nounlessCase (const std::vector<Case>& governed, Plurality plurality)
    {
        if (governed.size() == 2 && governed[0] == Case::Dative && governed[1] == Case::Accusative)
            return plurality == Plurality::One ? Case::Dative : Case::Accusative;
        if (governed[0] == Case::Prepositional && has (governed, Case::Accusative)) return Case::Accusative;
        return governed[0];
    }

    static bool agrees (const Option& option, const std::optional<NounInfo>& noun)
    {
        if (! noun) return false;
        return ! option.gender ? noun->hasPlural() && noun->has (option.c, true)
                               : noun->has (option.c, false) && noun->gender() == *option.gender;
    }

    std::optional<NounInfo> firstNoun (const Words& following) const
    {
        for (const auto& word : following)
            if (const auto noun = findNoun (word)) return noun;
        return std::nullopt;
    }

    /** "3,5" → три целых пять десятых; a measure after a fraction is genitive singular. */
    static Words decimal (long long whole, u16v fraction, const Measure* measure)
    {
        auto words = cardinal (whole, Case::Nominative, Gender::Feminine);
        words.push_back (pluralityOf (whole) == Plurality::One ? u"целая" : u"целых");
        const auto numerator = parseLong (fraction);
        append (words, cardinal (numerator, Case::Nominative, Gender::Feminine));
        static const char16_t* const denominators[] = { u"десят", u"сот", u"тысячн", u"десятитысячн", u"стотысячн", u"миллионн" };
        words.push_back (u16 (denominators[fraction.size() - 1]) + (pluralityOf (numerator) == Plurality::One ? u"ая" : u"ых"));
        if (measure != nullptr) words.push_back (measure->singular[(size_t) Case::Genitive]);
        return words;
    }

    static Case dateCase (const std::optional<u16>& previous, bool atSentenceStart, bool endsPhrase)
    {
        if (previous)
        {
            if (const auto* g = governs (*previous))
                return has (*g, Case::Genitive) ? Case::Genitive
                     : has (*g, Case::Dative) && g->size() == 1 ? Case::Dative
                     : Case::Accusative;
            if (in (nominativeDateCues, *previous)) return Case::Nominative;
        }
        // A date standing alone as a heading reads as nominative; in a sentence, "когда?" → genitive.
        return atSentenceStart && endsPhrase ? Case::Nominative : Case::Genitive;
    }

    static std::optional<u16> previousWord (const std::vector<Token>& output)
    {
        if (! output.empty() && output.back().kind == TokenKind::Word) return plain (output.back());
        return std::nullopt;
    }

    static bool sentenceStart (const std::vector<Token>& output)
    {
        if (output.empty()) return true;
        const auto& last = output.back();
        return last.kind == TokenKind::Boundary && (last.text == u"." || last.text == u"!" || last.text == u"?");
    }

    /** Up to three words after the number, stopping at punctuation, numbers and function words. */
    Words nextWords (size_t from) const
    {
        Words words;
        // A range "5-7 дней": the noun after the second number belongs to the first too.
        if (from + 1 < tokens.size() && tokens[from].kind == TokenKind::Number && from > 0
            && tokens[from].start == tokens[from - 1].start + tokens[from - 1].length + 1)
            ++from;
        for (auto j = from; j < tokens.size() && words.size() < 3; ++j)
        {
            if (tokens[j].kind != TokenKind::Word || tokens[j].afterHyphen) break;
            auto p = plain (tokens[j]);
            if (in (stopWords(), p)) break;
            words.push_back (std::move (p));
        }
        return words;
    }

    /** "по 2020 год", "до 2020 года": a preposition, a year and a year noun follow. */
    bool yearRangeFollows (size_t from) const
    {
        return from + 2 < tokens.size() && tokens[from].kind == TokenKind::Word && governs (plain (tokens[from])) != nullptr
            && tokens[from + 1].kind == TokenKind::Number && tokens[from + 1].text.size() == 4
            && tokens[from + 2].kind == TokenKind::Word && in (yearForms, plain (tokens[from + 2]));
    }

    /** Whether the phrase ends right after the word following the number (a "5 мая." heading). */
    bool phraseEndsAfter (size_t from) const
    {
        auto j = from;
        if (j < tokens.size() && tokens[j].kind == TokenKind::Word) ++j;
        if (j < tokens.size() && tokens[j].kind == TokenKind::Number) ++j;
        if (j < tokens.size() && tokens[j].kind == TokenKind::Word && in (yearForms, plain (tokens[j]))) ++j;
        return j >= tokens.size() || tokens[j].kind == TokenKind::Boundary;
    }

    static void emit (std::vector<Token>& output, const Words& words, int start, int length)
    {
        for (const auto& word : words)
            output.push_back ({ TokenKind::Word, word, start, length, false });
    }

    u16v text;
    const std::vector<Token>& tokens;
    const NounLexicon* nouns;
};
} // namespace

std::vector<Token> expandNumbers (u16v text, const std::vector<Token>& tokens, const NounLexicon* nouns)
{
    return Reader (text, tokens, nouns).expand();
}
} // namespace ruvoice
