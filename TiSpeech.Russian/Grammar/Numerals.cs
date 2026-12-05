namespace TiSpeech.Russian.Grammar;

/// <summary>
/// Cardinal and ordinal numerals in every case: "пять" → "пяти", "пятью";
/// "1996" → "тысяча девятьсот девяносто шестом". Pure tables and rules, no
/// dictionary: the reader (<see cref="NumberReader"/>) decides case and gender.
/// </summary>
public static class Numerals
{
    // Case order: Nominative, Genitive, Dative, Accusative, Instrumental, Prepositional.
    private static readonly string[][] OneForms =
    [
        ["один", "одного", "одному", "один", "одним", "одном"],
        ["одна", "одной", "одной", "одну", "одной", "одной"],
        ["одно", "одного", "одному", "одно", "одним", "одном"],
    ];

    private static readonly string[][] SmallForms = // 2..4; [0] of 2 is masculine/neuter
    [
        ["два", "двух", "двум", "два", "двумя", "двух"],
        ["три", "трёх", "трём", "три", "тремя", "трёх"],
        ["четыре", "четырёх", "четырём", "четыре", "четырьмя", "четырёх"],
    ];

    private static readonly string[] Simple = // 5..20 and 30: nominative; the rest by rule
        ["пять", "шесть", "семь", "восемь", "девять", "десять", "одиннадцать", "двенадцать", "тринадцать",
         "четырнадцать", "пятнадцать", "шестнадцать", "семнадцать", "восемнадцать", "девятнадцать", "двадцать"];

    private static readonly string[][] TensForms = // 20..90
    [
        ["двадцать", "двадцати", "двадцати", "двадцать", "двадцатью", "двадцати"],
        ["тридцать", "тридцати", "тридцати", "тридцать", "тридцатью", "тридцати"],
        ["сорок", "сорока", "сорока", "сорок", "сорока", "сорока"],
        ["пятьдесят", "пятидесяти", "пятидесяти", "пятьдесят", "пятьюдесятью", "пятидесяти"],
        ["шестьдесят", "шестидесяти", "шестидесяти", "шестьдесят", "шестьюдесятью", "шестидесяти"],
        ["семьдесят", "семидесяти", "семидесяти", "семьдесят", "семьюдесятью", "семидесяти"],
        ["восемьдесят", "восьмидесяти", "восьмидесяти", "восемьдесят", "восемьюдесятью", "восьмидесяти"],
        ["девяносто", "девяноста", "девяноста", "девяносто", "девяноста", "девяноста"],
    ];

    private static readonly string[][] HundredsForms = // 100..900
    [
        ["сто", "ста", "ста", "сто", "ста", "ста"],
        ["двести", "двухсот", "двумстам", "двести", "двумястами", "двухстах"],
        ["триста", "трёхсот", "трёмстам", "триста", "тремястами", "трёхстах"],
        ["четыреста", "четырёхсот", "четырёмстам", "четыреста", "четырьмястами", "четырёхстах"],
        ["пятьсот", "пятисот", "пятистам", "пятьсот", "пятьюстами", "пятистах"],
        ["шестьсот", "шестисот", "шестистам", "шестьсот", "шестьюстами", "шестистах"],
        ["семьсот", "семисот", "семистам", "семьсот", "семьюстами", "семистах"],
        ["восемьсот", "восьмисот", "восьмистам", "восемьсот", "восемьюстами", "восьмистах"],
        ["девятьсот", "девятисот", "девятистам", "девятьсот", "девятьюстами", "девятистах"],
    ];

    private sealed record Scale(long Size, bool Feminine, string[] Singular, string[] Plural, string OrdinalStem);

    private static readonly Scale[] Scales =
    [
        new(1_000_000_000, false,
            ["миллиард", "миллиарда", "миллиарду", "миллиард", "миллиардом", "миллиарде"],
            ["миллиарды", "миллиардов", "миллиардам", "миллиарды", "миллиардами", "миллиардах"], "миллиардн"),
        new(1_000_000, false,
            ["миллион", "миллиона", "миллиону", "миллион", "миллионом", "миллионе"],
            ["миллионы", "миллионов", "миллионам", "миллионы", "миллионами", "миллионах"], "миллионн"),
        new(1_000, true,
            ["тысяча", "тысячи", "тысяче", "тысячу", "тысячей", "тысяче"],
            ["тысячи", "тысяч", "тысячам", "тысячи", "тысячами", "тысячах"], "тысячн"),
    ];

    /// <summary>1 → one form; 2–4 → few; else many; 11–14 are many.</summary>
    public static Plurality PluralityOf(long n)
    {
        n = Math.Abs(n);
        var lastTwo = n % 100;
        if (lastTwo is >= 11 and <= 14) return Plurality.Many;
        return (n % 10) switch { 1 => Plurality.One, 2 or 3 or 4 => Plurality.Few, _ => Plurality.Many };
    }

    /// <summary>
    /// A cardinal in <paramref name="case"/>. <paramref name="gender"/> shapes
    /// the last 1 or 2; <paramref name="animate"/> makes a bare 1–4 in the
    /// accusative take the genitive form ("вижу двух студентов").
    /// </summary>
    public static List<string> Cardinal(long n, Case @case = Case.Nominative, Gender gender = Gender.Masculine,
        bool animate = false)
    {
        var words = new List<string>();
        if (n < 0)
        {
            words.Add("минус");
            n = -n;
        }
        if (n == 0)
        {
            words.Add(@case is Case.Nominative or Case.Accusative ? "ноль" : ZeroForms[(int)@case]);
            return words;
        }
        // Animate accusative: 1 always, 2–4 only on their own (22 студента stays "двадцать два").
        var animateAccusative = @case == Case.Accusative && animate && (n % 10 == 1 && n % 100 != 11 || n is >= 2 and <= 4);

        foreach (var scale in Scales)
        {
            var count = n / scale.Size % 1000;
            if (count == 0) continue;
            // A bare "тысяча", "миллион" in the nominative: nobody says "одна тысяча" for 1000.
            if (count != 1 || @case is not (Case.Nominative or Case.Accusative))
                BelowThousand(words, (int)count, @case, scale.Feminine ? Gender.Feminine : Gender.Masculine, animate: false,
                    bareOne: count == 1);
            words.Add(ScaleWord(scale, count, @case));
        }
        var rest = (int)(n % 1000);
        if (rest > 0) BelowThousand(words, rest, @case, gender, animateAccusative, bareOne: false);
        return words;
    }

    private static readonly string[] ZeroForms = ["ноль", "ноля", "нолю", "ноль", "нолём", "ноле"];

    private static string ScaleWord(Scale scale, long count, Case @case) =>
        (@case, PluralityOf(count)) switch
        {
            (_, Plurality.One) => scale.Singular[(int)@case],
            (Case.Nominative or Case.Accusative, Plurality.Few) => scale.Singular[(int)Case.Genitive],
            (Case.Nominative or Case.Accusative, Plurality.Many) => scale.Plural[(int)Case.Genitive],
            _ => scale.Plural[(int)@case],
        };

    /// <param name="bareOne">A count of exactly one before a scale word in an oblique case: "тысяче" needs no "одной".</param>
    private static void BelowThousand(List<string> words, int n, Case @case, Gender gender, bool animate, bool bareOne)
    {
        if (bareOne && n == 1) return;
        var c = (int)@case;
        if (n >= 100) words.Add(HundredsForms[n / 100 - 1][c]);
        n %= 100;
        if (n >= 20)
        {
            words.Add(TensForms[n / 10 - 2][c]);
            n %= 10;
        }
        if (n == 0) return;
        if (n == 1)
        {
            var form = OneForms[(int)gender][c];
            if (@case == Case.Accusative && animate && gender != Gender.Feminine) form = OneForms[(int)gender][(int)Case.Genitive];
            words.Add(form);
        }
        else if (n <= 4)
        {
            var form = SmallForms[n - 2][c];
            if (n == 2 && gender == Gender.Feminine && @case is Case.Nominative or Case.Accusative) form = "две";
            if (@case == Case.Accusative && animate) form = SmallForms[n - 2][(int)Case.Genitive];
            words.Add(form);
        }
        else words.Add(SimpleForm(Simple[n - 5], @case));
    }

    /// <summary>пять → пяти, пятью; восемь → восьми, восемью; двадцать → двадцати.</summary>
    private static string SimpleForm(string nominative, Case @case)
    {
        if (@case is Case.Nominative or Case.Accusative) return nominative;
        var stem = nominative[..^1]; // drop ь
        if (nominative == "восемь") return @case == Case.Instrumental ? "восемью" : "восьми";
        return @case == Case.Instrumental ? stem + "ью" : stem + "и";
    }

    // Ordinals.

    private static readonly string[] UnitStems = ["", "перв", "втор", "трет", "четвёрт", "пят", "шест", "седьм", "восьм", "девят"];
    private static readonly string[] TeenStems =
        ["десят", "одиннадцат", "двенадцат", "тринадцат", "четырнадцат", "пятнадцат", "шестнадцат", "семнадцат",
         "восемнадцат", "девятнадцат"];
    private static readonly string[] TenStems = ["", "", "двадцат", "тридцат", "сороков", "пятидесят", "шестидесят", "семидесят", "восьмидесят", "девяност"];
    private static readonly string[] HundredStems = ["", "сот", "двухсот", "трёхсот", "четырёхсот", "пятисот", "шестисот", "семисот", "восьмисот", "девятисот"];
    private static readonly HashSet<string> EndStressed = ["втор", "шест", "седьм", "восьм", "сороков"];

    // Endings of a hard adjective by gender (masculine, feminine, neuter, plural) and case.
    private static readonly string[][] HardEndings =
    [
        ["ый", "ого", "ому", "ый", "ым", "ом"],
        ["ая", "ой", "ой", "ую", "ой", "ой"],
        ["ое", "ого", "ому", "ое", "ым", "ом"],
        ["ые", "ых", "ым", "ые", "ыми", "ых"],
    ];

    private static readonly string[][] ThirdForms =
    [
        ["третий", "третьего", "третьему", "третий", "третьим", "третьем"],
        ["третья", "третьей", "третьей", "третью", "третьей", "третьей"],
        ["третье", "третьего", "третьему", "третье", "третьим", "третьем"],
        ["третьи", "третьих", "третьим", "третьи", "третьими", "третьих"],
    ];

    /// <summary>
    /// An ordinal: every part but the last stays a nominative cardinal
    /// ("тысяча девятьсот девяносто шестом"); round thousands and millions
    /// fuse ("двухтысячный"). <paramref name="gender"/> null means plural.
    /// </summary>
    public static List<string> Ordinal(long n, Case @case = Case.Nominative, Gender? gender = Gender.Masculine,
        bool animate = false)
    {
        if (n <= 0) return n == 0 ? [Adjective("нулев", @case, gender, animate, endStressed: true)] : Cardinal(n, @case, gender ?? Gender.Masculine);
        var words = new List<string>();
        var low = (int)(n % 1000);
        if (low != 0)
        {
            if (n >= 1000) words.AddRange(Cardinal(n - low));
            var hundreds = low / 100 * 100;
            var rest = low % 100;
            if (rest == 0)
            {
                words.Add(Adjective(HundredStems[hundreds / 100], @case, gender, animate, endStressed: false));
                return words;
            }
            if (hundreds > 0) words.Add(HundredsForms[hundreds / 100 - 1][0]);
            if (rest < 10) words.Add(UnitOrdinal(rest, @case, gender, animate));
            else if (rest < 20) words.Add(Adjective(TeenStems[rest - 10], @case, gender, animate, endStressed: false));
            else
            {
                if (rest % 10 == 0) words.Add(Adjective(TenStems[rest / 10], @case, gender, animate, EndStressed.Contains(TenStems[rest / 10])));
                else
                {
                    words.Add(TensForms[rest / 10 - 2][0]);
                    words.Add(UnitOrdinal(rest % 10, @case, gender, animate));
                }
            }
            return words;
        }
        // Round thousands, millions, billions: the count fuses with the scale.
        foreach (var scale in Enumerable.Reverse(Scales))
        {
            var count = n / scale.Size % 1000;
            if (count == 0) continue;
            var higher = n - n % (scale.Size * 1000);
            if (higher > 0) words.AddRange(Cardinal(higher));
            words.Add(Adjective(FusedPrefix((int)count) + scale.OrdinalStem, @case, gender, animate, endStressed: false));
            return words;
        }
        return words;
    }

    private static string UnitOrdinal(int unit, Case @case, Gender? gender, bool animate) =>
        unit == 3
            ? Third(@case, gender, animate)
            : Adjective(UnitStems[unit], @case, gender, animate, EndStressed.Contains(UnitStems[unit]));

    private static string Third(Case @case, Gender? gender, bool animate)
    {
        var g = gender is null ? 3 : (int)gender;
        if (@case == Case.Accusative && animate && g is 0 or 3) return ThirdForms[g][(int)Case.Genitive];
        return ThirdForms[g][(int)@case];
    }

    private static string Adjective(string stem, Case @case, Gender? gender, bool animate, bool endStressed)
    {
        var g = gender is null ? 3 : (int)gender;
        var c = @case == Case.Accusative && animate && g is 0 or 3 ? (int)Case.Genitive : (int)@case;
        var ending = HardEndings[g][c];
        if (endStressed && g == 0 && c is 0 or 3) ending = "ой";
        return stem + ending;
    }

    /// <summary>The count in a fused ordinal: 2 → "двух" (двухтысячный), 100 → "сто", 21 → "двадцатиодно".</summary>
    private static string FusedPrefix(int count)
    {
        if (count == 1) return "";
        if (count == 100) return "сто";
        var parts = new List<string>();
        BelowThousand(parts, count, Case.Genitive, Gender.Masculine, animate: false, bareOne: false);
        if (count % 10 == 1 && count % 100 != 11) parts[^1] = "одно";
        return string.Concat(parts);
    }
}

public enum Plurality { One, Few, Many }
