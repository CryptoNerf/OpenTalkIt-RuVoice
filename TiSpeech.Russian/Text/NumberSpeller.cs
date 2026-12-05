namespace TiSpeech.Russian.Text;

/// <summary>
/// Cardinal numbers in words, nominative case. Agreement with the noun that
/// follows and case government after prepositions come later (architecture,
/// section 4.1); this covers what any number needs: thousands, millions and
/// billions with the right noun form and feminine "одна/две тысячи".
/// </summary>
public static class NumberSpeller
{
    private static readonly string[] Units =
        ["", "один", "два", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять"];
    private static readonly string[] UnitsFeminine =
        ["", "одна", "две", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять"];
    private static readonly string[] Teens =
        ["десять", "одиннадцать", "двенадцать", "тринадцать", "четырнадцать", "пятнадцать",
         "шестнадцать", "семнадцать", "восемнадцать", "девятнадцать"];
    private static readonly string[] Tens =
        ["", "", "двадцать", "тридцать", "сорок", "пятьдесят", "шестьдесят", "семьдесят", "восемьдесят", "девяносто"];
    private static readonly string[] Hundreds =
        ["", "сто", "двести", "триста", "четыреста", "пятьсот", "шестьсот", "семьсот", "восемьсот", "девятьсот"];

    private static readonly (long Size, bool Feminine, string One, string Few, string Many)[] Scales =
    [
        (1_000_000_000, false, "миллиард", "миллиарда", "миллиардов"),
        (1_000_000, false, "миллион", "миллиона", "миллионов"),
        (1_000, true, "тысяча", "тысячи", "тысяч"),
    ];

    private static readonly string[] DigitNames =
        ["ноль", "один", "два", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять"];

    /// <summary>
    /// Words for a run of digits. Leading zeros and numbers past the billions
    /// are read digit by digit, the way people read codes and phone numbers.
    /// </summary>
    public static IReadOnlyList<string> Spell(string digits)
    {
        if (digits.Length == 0 || !digits.All(char.IsAsciiDigit))
            throw new ArgumentException("Expected ASCII digits.", nameof(digits));
        if ((digits.Length > 1 && digits[0] == '0') || digits.Length > 12)
            return digits.Select(d => DigitNames[d - '0']).ToList();
        return Spell(long.Parse(digits, System.Globalization.CultureInfo.InvariantCulture));
    }

    public static IReadOnlyList<string> Spell(long value)
    {
        if (value == 0) return ["ноль"];
        var words = new List<string>();
        if (value < 0)
        {
            words.Add("минус");
            value = -value;
        }
        foreach (var (size, feminine, one, few, many) in Scales)
        {
            var count = value / size;
            if (count == 0) continue;
            // A bare "тысяча", "миллион": nobody says "одна тысяча" for 1000.
            if (count != 1) AppendBelowThousand(words, (int)count, feminine);
            words.Add(Plural(count, one, few, many));
            value %= size;
        }
        AppendBelowThousand(words, (int)value, feminine: false);
        return words;
    }

    /// <summary>Russian plural choice: 1 → one, 2–4 → few, else many (11–14 are many).</summary>
    public static string Plural(long n, string one, string few, string many)
    {
        var lastTwo = n % 100;
        var last = n % 10;
        if (lastTwo is >= 11 and <= 14) return many;
        return last switch { 1 => one, 2 or 3 or 4 => few, _ => many };
    }

    private static void AppendBelowThousand(List<string> words, int n, bool feminine)
    {
        if (n >= 100) words.Add(Hundreds[n / 100]);
        n %= 100;
        if (n is >= 10 and <= 19)
        {
            words.Add(Teens[n - 10]);
            return;
        }
        if (n >= 20) words.Add(Tens[n / 10]);
        n %= 10;
        if (n > 0) words.Add((feminine ? UnitsFeminine : Units)[n]);
    }
}
