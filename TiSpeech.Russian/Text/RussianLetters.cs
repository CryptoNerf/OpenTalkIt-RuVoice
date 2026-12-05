namespace TiSpeech.Russian.Text;

/// <summary>
/// Character helpers that need no culture data: the browser build runs with
/// InvariantGlobalization, so nothing here relies on ICU, CultureInfo or
/// string.Normalize.
/// </summary>
public static class RussianLetters
{
    /// <summary>Internal stress marker: written before the stressed vowel, as in "мол+око".</summary>
    public const char StressMark = '+';

    public const string Vowels = "аеёиоуыэюя";

    public static bool IsCyrillic(char c) => c is >= 'Ѐ' and <= 'ӿ';

    public static bool IsVowel(char c) => Vowels.Contains(c);

    public static bool IsLatin(char c) => c is >= 'a' and <= 'z' or >= 'A' and <= 'Z';

    public static bool IsCombiningMark(char c) => c is >= '̀' and <= 'ͯ';

    public static char ToLower(char c) => c switch
    {
        >= 'А' and <= 'Я' => (char)(c + 0x20),
        'Ё' => 'ё',
        >= 'Ѐ' and <= 'Џ' => (char)(c + 0x50),
        >= 'A' and <= 'Z' => (char)(c + 0x20),
        _ => c,
    };

    public static int CountVowels(string word) => word.Count(IsVowel);

    /// <summary>Dictionary key: lower case, ё folded to е, no stress marks.</summary>
    public static string Key(string word) =>
        string.Concat(word.Where(c => c != StressMark).Select(c => c == 'ё' ? 'е' : c));

    /// <summary>
    /// Split "мол+око" into its letters and the index of the stressed letter
    /// (-1 when unmarked). A mark not followed by a vowel is dropped.
    /// </summary>
    public static (string Letters, int Stress) ParseMarked(string marked)
    {
        var letters = new System.Text.StringBuilder(marked.Length);
        var stress = -1;
        for (var i = 0; i < marked.Length; i++)
        {
            if (marked[i] == StressMark)
            {
                if (i + 1 < marked.Length && IsVowel(marked[i + 1]) && stress < 0)
                    stress = letters.Length;
                continue;
            }
            letters.Append(marked[i]);
        }
        return (letters.ToString(), stress);
    }

    /// <summary>"молоко", 5 → "молок+о".</summary>
    public static string Mark(string letters, int stress) =>
        stress < 0 ? letters : letters[..stress] + StressMark + letters[stress..];
}
