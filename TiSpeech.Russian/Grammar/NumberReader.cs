using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Grammar;

/// <summary>
/// Reads numbers in context (architecture section 4.1): replaces each number
/// token, with what belongs to it, by the words that say it.
/// <list type="bullet">
/// <item>Agreement with the noun that follows, found in the noun lexicon:
/// "2 книги" → две, "21 день" → двадцать один, "в 5 домах" → пяти,
/// "с 3 друзьями" → тремя, "вижу 2 студентов" → двух.</item>
/// <item>Case from the preposition before it when there is no noun: "до 5" → пяти.</item>
/// <item>Ordinals: written suffixes ("5-й", "90-х"), years ("в 1996 году"),
/// dates ("5 мая", "05.12.2026"), and a singular noun no cardinal can govern
/// ("на 3 этаже" → третьем).</item>
/// <item>Thousands groups ("10 000"), decimals ("3,5"), time ("10:30"),
/// negatives, and the symbols %, $, €, ₽.</item>
/// </list>
/// </summary>
public sealed class NumberReader(INounLexicon? nouns)
{
    private static readonly Case[] AllCases =
        [Case.Nominative, Case.Accusative, Case.Genitive, Case.Dative, Case.Instrumental, Case.Prepositional];

    private static readonly Dictionary<string, Case[]> Governs =
        Prepositions.All.ToDictionary(p => p, p => Prepositions.Governs(p)!, StringComparer.Ordinal);

    /// <summary>Words that end the look-ahead for the noun: prepositions, conjunctions.</summary>
    private static readonly HashSet<string> StopWords =
    [
        .. Governs.Keys, "и", "или", "а", "но", "что", "чтобы", "как", "когда", "если", "то", "же", "ли", "не", "ни",
    ];

    private static readonly string[] Months =
        ["января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа", "сентября", "октября", "ноября", "декабря"];

    private static readonly HashSet<string> YearForms =
        ["год", "года", "году", "годом", "годе", "годы", "годов", "годам", "годами", "годах"];

    /// <summary>
    /// Nouns that a number in the singular names the place in a sequence of:
    /// "в 21 веке" is двадцать первом, "в 1 классе" первом, not "одном".
    /// </summary>
    private static readonly HashSet<string> OrdinalNouns = Forms(
        ("век", "а у ом е"), ("класс", "а у ом е"), ("этаж", "а у ом е"), ("курс", "а у ом е"), ("квартал", "а у ом е"),
        ("раунд", "а у ом е"), ("сезон", "а у ом е"), ("тур", "а у ом е"), ("съезд", "а у ом е"), ("семестр", "а у ом е"),
        ("том", "а у ом е"), ("выпуск", "а у ом е"), ("тайм", "а у ом е"), ("уровень", ""), ("уровн", "я ю ем е"),
        ("глав", "а ы е у ой"), ("квартир", "а ы е у ой"), ("палат", "а ы е у ой"), ("серия", ""), ("сери", "и ю ей"),
        ("мест", "о е у ом"), ("поколение", ""), ("поколени", "я ю ем и"), ("столетие", ""), ("столети", "я ю ем и"));

    private static HashSet<string> Forms(params (string Stem, string Endings)[] lemmas)
    {
        var set = new HashSet<string>(StringComparer.Ordinal);
        foreach (var (stem, endings) in lemmas)
        {
            if (endings.Length == 0) set.Add(stem);
            else foreach (var ending in endings.Split(' ')) set.Add(stem + ending);
            if (stem is "век" or "класс" or "этаж" or "курс" or "квартал" or "раунд" or "сезон" or "тур" or "съезд"
                or "семестр" or "том" or "выпуск" or "тайм") set.Add(stem);
        }
        return set;
    }

    /// <summary>Words after which a date is a nominative ("сегодня 5 мая" → пятое).</summary>
    private static readonly HashSet<string> NominativeDateCues =
        ["сегодня", "завтра", "вчера", "послезавтра", "позавчера", "было", "будет", "был", "была", "это", "наступило", "наступит"];

    private sealed record Measure(string[] Singular, string[] Plural, Gender Gender);

    private static readonly Measure Percent = new(
        ["процент", "процента", "проценту", "процент", "процентом", "проценте"],
        ["процентов", "процентов", "процентам", "процентов", "процентами", "процентах"], Gender.Masculine);
    private static readonly Measure Dollar = new(
        ["доллар", "доллара", "доллару", "доллар", "долларом", "долларе"],
        ["долларов", "долларов", "долларам", "долларов", "долларами", "долларах"], Gender.Masculine);
    private static readonly Measure Ruble = new(
        ["рубль", "рубля", "рублю", "рубль", "рублём", "рубле"],
        ["рублей", "рублей", "рублям", "рублей", "рублями", "рублях"], Gender.Masculine);
    private static readonly Measure Euro = new(
        ["евро", "евро", "евро", "евро", "евро", "евро"], ["евро", "евро", "евро", "евро", "евро", "евро"], Gender.Masculine);

    private static Measure? MeasureFor(char symbol) => symbol switch
    {
        '%' => Percent, '$' => Dollar, '₽' => Ruble, '€' => Euro, _ => null,
    };

    /// <summary>Returns the tokens with numbers replaced by Word tokens spanning the original number text.</summary>
    public List<Token> Expand(string text, IReadOnlyList<Token> tokens)
    {
        var output = new List<Token>(tokens.Count + 8);
        for (var i = 0; i < tokens.Count; i++)
        {
            var token = tokens[i];
            if (token.Kind != TokenKind.Number)
            {
                // A currency sign before a number belongs to it ("$5"); it is read after.
                if (token.Kind == TokenKind.Symbol && MeasureFor(text[token.Start]) is { } && text[token.Start] != '%'
                    && i + 1 < tokens.Count && tokens[i + 1].Kind == TokenKind.Number && tokens[i + 1].Start == token.Start + 1)
                    continue;
                output.Add(token);
                continue;
            }
            i = ReadNumber(text, tokens, i, output);
        }
        return output;
    }

    /// <summary>Reads the number at <paramref name="i"/> and what belongs to it; returns the last token index used.</summary>
    private int ReadNumber(string text, IReadOnlyList<Token> tokens, int i, List<Token> output)
    {
        var first = tokens[i];
        var start = first.Start;
        var last = i;
        var digits = first.Text;

        Token? Next(int j) => j < tokens.Count ? tokens[j] : null;
        bool Adjacent(Token a, Token? b) => b is not null && b.Start == a.Start + a.Length;
        bool Separator(Token a, Token? b, string chars) =>
            b is { Kind: TokenKind.Boundary } && Adjacent(a, b) && chars.Contains(text[b.Start]) && b.Length == 1;

        // Date dd.mm.yyyy (or yy).
        if (first.Text.Length <= 2 && Separator(first, Next(i + 1), ".") && Next(i + 2) is { Kind: TokenKind.Number } month
            && Adjacent(Next(i + 1)!, month) && month.Text.Length <= 2 && Separator(month, Next(i + 3), ".")
            && Next(i + 4) is { Kind: TokenKind.Number } year && Adjacent(Next(i + 3)!, year) && year.Text.Length is 2 or 4
            && int.Parse(first.Text) is >= 1 and <= 31 && int.Parse(month.Text) is >= 1 and <= 12)
        {
            var y = int.Parse(year.Text);
            if (year.Text.Length == 2) y += y <= 30 ? 2000 : 1900;
            var words = new List<string>();
            var dateCase = DateCase(PreviousWord(output), SentenceStart(output), endsPhrase: true);
            words.AddRange(Numerals.Ordinal(int.Parse(first.Text), dateCase, Gender.Neuter));
            words.Add(Months[int.Parse(month.Text) - 1]);
            words.AddRange(Numerals.Ordinal(y, Case.Genitive));
            if (!(Next(i + 5) is { Kind: TokenKind.Word } yearWord && YearForms.Contains(Plain(yearWord)))) words.Add("года");
            Emit(output, words, start, year.Start + year.Length - start);
            return i + 4;
        }

        // Time hh:mm.
        if (first.Text.Length <= 2 && Separator(first, Next(i + 1), ":") && Next(i + 2) is { Kind: TokenKind.Number } minutes
            && Adjacent(Next(i + 1)!, minutes) && minutes.Text.Length == 2 && int.Parse(first.Text) <= 24 && int.Parse(minutes.Text) <= 59)
        {
            var words = Numerals.Cardinal(int.Parse(first.Text));
            var m = int.Parse(minutes.Text);
            if (m == 0) words.AddRange(["ноль", "ноль"]);
            else
            {
                if (m < 10) words.Add("ноль");
                words.AddRange(Numerals.Cardinal(m));
            }
            Emit(output, words, start, minutes.Start + minutes.Length - start);
            return i + 2;
        }

        // Thousands groups: "10 000", "1 250 000".
        while (first.Text.Length <= 3 && Next(last + 1) is { Kind: TokenKind.Number } group
               && group.Text.Length == 3 && group.Start == tokens[last].Start + tokens[last].Length + 1
               && text[group.Start - 1] is ' ' or '\u00A0' or '\u202F' or '\u2009')
        {
            digits += group.Text;
            last++;
        }

        // Decimal: "3,5", "2.75".
        string? fraction = null;
        if (last == i && Separator(first, Next(i + 1), ",.") && Next(i + 2) is { Kind: TokenKind.Number } decimals
            && Adjacent(Next(i + 1)!, decimals) && decimals.Text.Length <= 6)
        {
            fraction = decimals.Text;
            last = i + 2;
        }

        var end = tokens[last].Start + tokens[last].Length;

        // A minus written before the number: "-5", "−5".
        var negative = start > 0 && text[start - 1] is '-' or '−' && (start == 1 || !char.IsLetterOrDigit(text[start - 2]));
        if (negative && output.Count > 0 && output[^1] is { Kind: TokenKind.Boundary } dash && dash.Start == start - 1)
            output.RemoveAt(output.Count - 1);
        if (negative) start--;

        // Ordinal suffix: "5-й", "90-х", "1-го".
        string? suffix = null;
        if (fraction is null && Next(last + 1) is { Kind: TokenKind.Word } word && word.Start == end + 1
            && text[end] is '-' or '‐' or '‑' && OrdinalSuffix.IsSuffix(Plain(word)))
        {
            suffix = Plain(word);
            last++;
            end = word.Start + word.Length;
        }

        // A measure sign after it ("5%", "5 %") or before it ("$5").
        Measure? measure = null;
        if (Next(last + 1) is { Kind: TokenKind.Symbol } sign && MeasureFor(text[sign.Start]) is { } after
            && sign.Start - end <= 1)
        {
            measure = after;
            last++;
            end = sign.Start + sign.Length;
        }
        else if (start > 0 && MeasureFor(text[start - 1]) is { } before && text[start - 1] != '%')
        {
            measure = before;
            start--;
        }

        var previous = PreviousWord(output);
        var next = NextWords(tokens, last + 1);
        List<string> spoken;

        if (digits.Length > 12 || (digits.Length > 1 && digits[0] == '0' && fraction is null))
            spoken = digits.Select(d => d == '0' ? "ноль" : Numerals.Cardinal(d - '0')[0]).ToList();
        else
        {
            var n = long.Parse(digits, System.Globalization.CultureInfo.InvariantCulture) * (negative ? -1 : 1);
            spoken = fraction is not null
                ? Decimal(n, fraction, measure)
                : Read(n, previous, next, suffix, measure, SentenceStart(output), PhraseEndsAfter(tokens, last + 1),
                    YearRangeFollows(tokens, last + 1));
        }
        Emit(output, spoken, start, end - start);
        return last;
    }

    private List<string> Read(long n, string? previous, List<string> next, string? suffix, Measure? measure,
        bool sentenceStart, bool phraseEndsAfterNext, bool yearRangeStart = false)
    {
        var governed = previous is not null && Governs.TryGetValue(previous, out var g) ? g : null;
        var candidates = governed ?? AllCases;
        var plurality = Numerals.PluralityOf(n);

        // The first year of a range: "с 2010 по 2020 год" → с две тысячи десятого.
        if (yearRangeStart && n is >= 1000 and <= 2999)
            return Numerals.Ordinal(n, governed is null ? Case.Nominative : NounlessCase(governed, plurality));

        if (measure is not null)
        {
            var c = governed is null ? Case.Nominative : NounlessCase(governed, plurality);
            var words = Numerals.Cardinal(n, c, measure.Gender);
            words.Add(MeasureWord(measure, n, c));
            return words;
        }

        // Ordinal by written suffix.
        if (suffix is not null)
        {
            if (OrdinalSuffix.CardinalCase(suffix, n) is { } cardinalCase)
                return Numerals.Cardinal(n, cardinalCase);
            var noun = FindNoun(next);
            var options = OrdinalSuffix.Options(suffix);
            var chosen = options.FirstOrDefault(o => candidates.Contains(o.Case) && Agrees(o, noun))
                         ?? options.FirstOrDefault(o => Agrees(o, noun))
                         ?? options.FirstOrDefault(o => candidates.Contains(o.Case))
                         ?? options[0];
            return Numerals.Ordinal(n, chosen.Case, chosen.Gender);
        }

        var nextWord = next.Count > 0 ? next[0] : null;

        // Dates: "5 мая".
        if (nextWord is not null && Array.IndexOf(Months, nextWord) >= 0 && n is >= 1 and <= 31)
            return Numerals.Ordinal(n, DateCase(previous, sentenceStart, phraseEndsAfterNext), Gender.Neuter);

        // A year after a month: "5 мая 2024" (года may be left out).
        if (previous is not null && Array.IndexOf(Months, previous) >= 0 && n is >= 1000 and <= 2999)
        {
            var words = Numerals.Ordinal(n, Case.Genitive);
            if (nextWord is null || !YearForms.Contains(nextWord)) words.Add("года");
            return words;
        }

        // Years: "в 1996 году", "1990 год", "с 2000 года".
        if (nextWord is not null && YearForms.Contains(nextWord) && n is >= 1000 and <= 2999
            && nouns?.Find(nextWord) is { } year)
        {
            var c = candidates.FirstOrDefault(c => year.Has(c, plural: false) || year.Has(c, plural: true), Case.Nominative);
            if (nextWord == "году") c = governed?.Contains(Case.Prepositional) == true ? Case.Prepositional : Case.Dative;
            return Numerals.Ordinal(n, c);
        }

        // Cardinal agreeing with the best-fitting noun among the next words.
        (Case Case, NounInfo Noun)? best = null;
        var bestRank = int.MaxValue;
        NounInfo? firstNoun = null;
        foreach (var word in next)
        {
            if (nouns?.Find(word) is not { } noun) continue;
            firstNoun ??= noun;
            for (var rank = 0; rank < candidates.Length && rank < bestRank; rank++)
            {
                if (!Fits(n, candidates[rank], noun)) continue;
                best = (candidates[rank], noun);
                bestRank = rank;
                break;
            }
        }
        if (best is { } fit)
        {
            if (plurality == Plurality.One && next.Any(OrdinalNouns.Contains))
                return Numerals.Ordinal(n, fit.Case, fit.Noun.Gender, fit.Noun.IsAnimate);
            return Numerals.Cardinal(n, fit.Case, fit.Noun.Gender, fit.Noun.IsAnimate);
        }

        // A singular noun no cardinal can govern: an ordinal ("на 3 этаже", "5 класс").
        if (firstNoun is { } single && n is > 0 and < 1_000_000)
        {
            foreach (var c in candidates)
                if (single.Has(c, plural: false) && !single.PluralOnly())
                    return Numerals.Ordinal(n, c, single.Gender, single.IsAnimate);
        }

        if (firstNoun is { } any)
            return Numerals.Cardinal(n, governed is null ? Case.Nominative : NounlessCase(governed, plurality), any.Gender);
        return Numerals.Cardinal(n, governed is null ? Case.Nominative : NounlessCase(governed, plurality));
    }

    /// <summary>Whether a cardinal <paramref name="n"/> in <paramref name="c"/> can govern this noun form.</summary>
    private static bool Fits(long n, Case c, NounInfo noun) => Numerals.PluralityOf(n) switch
    {
        Plurality.One => noun.Has(c, plural: false),
        Plurality.Few when c is Case.Nominative or Case.Accusative => noun.Has(Case.Genitive, plural: false),
        _ when c is Case.Nominative or Case.Accusative => noun.Has(Case.Genitive, plural: true),
        _ => noun.Has(c, plural: true),
    };

    /// <summary>The case for a number with no noun after it: "в 5" (time) → accusative, "по 1" → dative.</summary>
    private static Case NounlessCase(Case[] governed, Plurality plurality)
    {
        if (governed is [Case.Dative, Case.Accusative]) return plurality == Plurality.One ? Case.Dative : Case.Accusative;
        if (governed[0] == Case.Prepositional && governed.Contains(Case.Accusative)) return Case.Accusative;
        return governed[0];
    }

    private static bool Agrees(OrdinalSuffix.Option option, NounInfo? noun) =>
        noun is { } n && (option.Gender is null ? n.HasPlural && n.Has(option.Case, plural: true)
            : n.Has(option.Case, plural: false) && n.Gender == option.Gender);

    private NounInfo? FindNoun(List<string> next)
    {
        foreach (var word in next)
            if (nouns?.Find(word) is { } noun) return noun;
        return null;
    }

    private static string MeasureWord(Measure measure, long n, Case c) => (c, Numerals.PluralityOf(n)) switch
    {
        (_, Plurality.One) => measure.Singular[(int)c],
        (Case.Nominative or Case.Accusative, Plurality.Few) => measure.Singular[(int)Case.Genitive],
        (Case.Nominative or Case.Accusative, Plurality.Many) => measure.Plural[(int)Case.Genitive],
        _ => measure.Plural[(int)c],
    };

    /// <summary>"3,5" → три целых пять десятых; a measure after a fraction is genitive singular.</summary>
    private static List<string> Decimal(long whole, string fraction, Measure? measure)
    {
        var words = Numerals.Cardinal(whole, Case.Nominative, Gender.Feminine);
        words.Add(Numerals.PluralityOf(whole) == Plurality.One ? "целая" : "целых");
        var numerator = long.Parse(fraction, System.Globalization.CultureInfo.InvariantCulture);
        words.AddRange(Numerals.Cardinal(numerator, Case.Nominative, Gender.Feminine));
        string[] denominators = ["десят", "сот", "тысячн", "десятитысячн", "стотысячн", "миллионн"];
        words.Add(denominators[fraction.Length - 1] + (Numerals.PluralityOf(numerator) == Plurality.One ? "ая" : "ых"));
        if (measure is not null) words.Add(measure.Singular[(int)Case.Genitive]);
        return words;
    }

    private static Case DateCase(string? previous, bool sentenceStart, bool endsPhrase)
    {
        if (previous is not null)
        {
            if (Governs.TryGetValue(previous, out var governed))
                return governed.Contains(Case.Genitive) ? Case.Genitive
                    : governed.Contains(Case.Dative) && governed.Length == 1 ? Case.Dative
                    : Case.Accusative;
            if (NominativeDateCues.Contains(previous)) return Case.Nominative;
        }
        // A date standing alone as a heading reads as nominative; in a sentence, "когда?" → genitive.
        return sentenceStart && endsPhrase ? Case.Nominative : Case.Genitive;
    }

    private static string Plain(Token token) => RussianLetters.ParseMarked(token.Text).Letters;

    private static string? PreviousWord(List<Token> output) =>
        output.Count > 0 && output[^1].Kind == TokenKind.Word ? Plain(output[^1]) : null;

    private static bool SentenceStart(List<Token> output) =>
        output.Count == 0 || output[^1] is { Kind: TokenKind.Boundary, Text: "." or "!" or "?" };

    /// <summary>Up to three words after the number, stopping at punctuation, numbers and function words.</summary>
    private static List<string> NextWords(IReadOnlyList<Token> tokens, int from)
    {
        var words = new List<string>(3);
        // A range "5-7 дней": the noun after the second number belongs to the first too.
        if (from + 1 < tokens.Count && tokens[from].Kind == TokenKind.Number && from > 0
            && tokens[from].Start == tokens[from - 1].Start + tokens[from - 1].Length + 1)
            from++;
        for (var j = from; j < tokens.Count && words.Count < 3; j++)
        {
            if (tokens[j].Kind != TokenKind.Word || tokens[j].AfterHyphen) break;
            var plain = Plain(tokens[j]);
            if (StopWords.Contains(plain)) break;
            words.Add(plain);
        }
        return words;
    }

    /// <summary>"по 2020 год", "до 2020 года": a preposition, a year and a year noun follow.</summary>
    private static bool YearRangeFollows(IReadOnlyList<Token> tokens, int from) =>
        from + 2 < tokens.Count && tokens[from].Kind == TokenKind.Word && Governs.ContainsKey(Plain(tokens[from]))
        && tokens[from + 1] is { Kind: TokenKind.Number, Text.Length: 4 }
        && tokens[from + 2].Kind == TokenKind.Word && YearForms.Contains(Plain(tokens[from + 2]));

    /// <summary>Whether the phrase ends right after the word following the number (a "5 мая." heading).</summary>
    private static bool PhraseEndsAfter(IReadOnlyList<Token> tokens, int from)
    {
        var j = from;
        if (j < tokens.Count && tokens[j].Kind == TokenKind.Word) j++;
        if (j < tokens.Count && tokens[j].Kind == TokenKind.Number) j++;
        if (j < tokens.Count && tokens[j].Kind == TokenKind.Word && YearForms.Contains(Plain(tokens[j]))) j++;
        return j >= tokens.Count || tokens[j].Kind == TokenKind.Boundary;
    }

    private static void Emit(List<Token> output, List<string> words, int start, int length)
    {
        foreach (var word in words) output.Add(new Token(TokenKind.Word, word, start, length));
    }
}

internal static class NounInfoExtensions
{
    public static bool PluralOnly(this NounInfo noun) => noun.Flags.HasFlag(NounFlags.PluralOnly) || !noun.HasSingular;
}

/// <summary>What a written ordinal ending ("-й", "-го", "-х") can mean.</summary>
internal static class OrdinalSuffix
{
    /// <param name="Gender">Null for plural.</param>
    public sealed record Option(Case Case, Gender? Gender);

    private static readonly Dictionary<string, Option[]> Map = Build();

    private static Dictionary<string, Option[]> Build()
    {
        const Gender m = Gender.Masculine, f = Gender.Feminine, n = Gender.Neuter;
        var map = new Dictionary<string, Option[]>(StringComparer.Ordinal);
        void Add(string[] endings, params Option[] options)
        {
            foreach (var e in endings) map[e] = options;
        }
        Add(["ый", "ий"], new Option(Case.Nominative, m), new Option(Case.Accusative, m));
        // "-й" also stands for "-ой": "в 5-й квартире" is пятой.
        Add(["й"], new Option(Case.Nominative, m), new Option(Case.Accusative, m), new Option(Case.Genitive, f),
            new Option(Case.Dative, f), new Option(Case.Instrumental, f), new Option(Case.Prepositional, f));
        Add(["ой"], new Option(Case.Nominative, m), new Option(Case.Genitive, f), new Option(Case.Dative, f), new Option(Case.Instrumental, f), new Option(Case.Prepositional, f));
        Add(["ей"], new Option(Case.Genitive, f), new Option(Case.Dative, f), new Option(Case.Instrumental, f), new Option(Case.Prepositional, f));
        Add(["го", "ого", "его"], new Option(Case.Genitive, m), new Option(Case.Genitive, n), new Option(Case.Accusative, m));
        Add(["му", "ому", "ему"], new Option(Case.Dative, m), new Option(Case.Dative, n));
        Add(["м", "ым", "им"], new Option(Case.Prepositional, m), new Option(Case.Prepositional, n), new Option(Case.Instrumental, m),
            new Option(Case.Instrumental, n), new Option(Case.Dative, null));
        Add(["ом", "ем"], new Option(Case.Prepositional, m), new Option(Case.Prepositional, n));
        Add(["я", "ая", "яя"], new Option(Case.Nominative, f));
        Add(["ю", "ую", "юю"], new Option(Case.Accusative, f));
        Add(["е", "ое", "ее"], new Option(Case.Nominative, n), new Option(Case.Accusative, n), new Option(Case.Nominative, null), new Option(Case.Accusative, null));
        Add(["ые", "ие"], new Option(Case.Nominative, null), new Option(Case.Accusative, null));
        Add(["х", "ых", "их"], new Option(Case.Prepositional, null), new Option(Case.Genitive, null), new Option(Case.Accusative, null));
        Add(["ми", "ыми", "ими"], new Option(Case.Instrumental, null));
        return map;
    }

    public static bool IsSuffix(string text) => Map.ContainsKey(text) || text == "ти";

    public static Option[] Options(string suffix) => Map[suffix];

    /// <summary>Endings that make a cardinal, not an ordinal: "5-ти" → пяти, "2-х" → двух.</summary>
    public static Case? CardinalCase(string suffix, long n) => suffix switch
    {
        "ти" => Case.Genitive,
        "х" when n % 10 is >= 2 and <= 4 && n % 100 is < 10 or > 20 && n < 100 => Case.Genitive,
        _ => null,
    };
}
