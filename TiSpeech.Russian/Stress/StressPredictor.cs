using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>
/// Last resort for words no dictionary knows. A handful of productive
/// suffixes fix the stress reliably; otherwise the penultimate syllable.
///
/// This is a placeholder for the statistical suffix model of architecture
/// section 4.2, which will be learned from the full form dictionary. Words
/// it answers are flagged <see cref="StressSource.Predicted"/> so the
/// analysis view and the metrics can single them out.
/// </summary>
public static class StressPredictor
{
    /// <summary>
    /// Suffix → which of its vowels is stressed (0 = first vowel of the suffix,
    /// -1 = the vowel before the suffix). Longest suffix first.
    /// </summary>
    private static readonly (string Suffix, int Vowel)[] Rules =
    [
        ("ировать", 0), ("ированный", 0), ("ирование", 0), ("ировка", 0),
        ("ологический", 2), ("ология", 1), ("ологии", 1),
        ("ический", 0), ("ическая", 0), ("ическое", 0), ("ические", 0), ("ического", 0), ("ически", 0),
        ("ациями", 0), ("ация", 0), ("ации", 0), ("ацию", 0), ("ацией", 0),
        ("ция", -1), ("ции", -1), ("цию", -1),
        ("альный", 0), ("альная", 0), ("альное", 0), ("альные", 0), ("ально", 0),
        ("ичный", 0), ("ичная", 0), ("ичное", 0), ("ично", 0),
        ("ивный", 0), ("ивная", 0), ("ивное", 0), ("ивно", 0),
        ("онный", 0), ("онная", 0), ("онное", 0), ("онные", 0),
        ("ание", 0), ("ания", 0), ("анию", 0), ("яние", 0), ("ение", 0), ("ения", 0), ("ению", 0),
        ("изм", 0), ("изма", 0), ("исты", 0), ("иста", 0), ("ист", 0),
        ("тура", 0), ("туры", 0),
        ("ость", -1), ("ости", -1),
    ];

    public static int Predict(string letters)
    {
        var vowels = new List<int>();
        for (var i = 0; i < letters.Length; i++)
            if (RussianLetters.IsVowel(letters[i])) vowels.Add(i);
        if (vowels.Count == 0) return -1;
        if (vowels.Count == 1) return vowels[0];

        foreach (var (suffix, vowel) in Rules)
        {
            if (!letters.EndsWith(suffix, StringComparison.Ordinal) || letters.Length == suffix.Length) continue;
            var suffixStart = letters.Length - suffix.Length;
            var inSuffix = vowels.FindIndex(v => v >= suffixStart);
            var target = inSuffix + vowel;
            if (inSuffix >= 0 && target >= 0 && target < vowels.Count) return vowels[target];
        }
        return vowels[^2];
    }
}
