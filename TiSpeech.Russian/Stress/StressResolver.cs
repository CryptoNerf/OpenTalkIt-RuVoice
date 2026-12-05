using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>Where a word's stress came from, in the order they are consulted.</summary>
public enum StressSource
{
    /// <summary>The text marked it: "зам+ок" or a combining acute accent.</summary>
    Markup,
    UserLexicon,
    /// <summary>ё is always stressed.</summary>
    Yo,
    Dictionary,
    /// <summary>The dictionary lists several readings and the default was taken: worth checking.</summary>
    Homograph,
    /// <summary>A homograph whose reading the words around it chose (<see cref="ContextualStress"/>).</summary>
    Context,
    /// <summary>A word with a single vowel.</summary>
    Monosyllable,
    /// <summary>An unstressed preposition, particle or conjunction.</summary>
    Clitic,
    /// <summary>Guessed by <see cref="StressPredictor"/>: worth checking.</summary>
    Predicted,
    /// <summary>The word has no vowel ("в", "к", "с").</summary>
    None,
}

/// <param name="Letters">Lower-case letters, with ё where the lexicon restored it.</param>
/// <param name="Stress">Index of the stressed vowel in <paramref name="Letters"/>, or -1.</param>
public sealed record StressedWord(string Letters, int Stress, StressSource Source)
{
    public string Marked => RussianLetters.Mark(Letters, Stress);

    /// <summary>For a <see cref="StressSource.Homograph"/>: the other readings, marked ("з+амок").</summary>
    public IReadOnlyList<string> Alternatives { get; init; } = [];
}

/// <summary>A source of stress for whole word forms.</summary>
public interface IStressSource
{
    string Name { get; }
    /// <summary>The stressed form of <paramref name="letters"/> (lower case, no marks), or null.</summary>
    StressedWord? Find(string letters);
}

/// <summary>
/// The stress chain of architecture section 4.2. The first source that
/// answers wins: markup, the user's lexicon, ё, the dictionaries, a single
/// vowel, and finally the predictor. Clitics stay unstressed unless marked.
/// </summary>
public sealed class StressResolver(IReadOnlyList<IStressSource> userSources, IReadOnlyList<IStressSource> dictionaries,
    IStressPredictor? predictor = null)
{
    private readonly IStressPredictor _predictor = predictor ?? RuleStressPredictor.Instance;

    public StressedWord Resolve(string marked, bool isClitic)
    {
        var (letters, stress) = RussianLetters.ParseMarked(marked);
        if (stress >= 0) return new StressedWord(letters, stress, StressSource.Markup);

        foreach (var source in userSources)
            if (source.Find(letters) is { } found) return found;

        var yo = letters.LastIndexOf('ё');
        if (yo >= 0) return new StressedWord(letters, yo, StressSource.Yo);

        if (isClitic) return new StressedWord(letters, -1, StressSource.Clitic);

        foreach (var source in dictionaries)
            if (source.Find(letters) is { } found) return found;

        var vowels = RussianLetters.CountVowels(letters);
        if (vowels == 0) return new StressedWord(letters, -1, StressSource.None);
        if (vowels == 1)
            return new StressedWord(letters, letters.IndexOf(letters.First(RussianLetters.IsVowel)), StressSource.Monosyllable);

        return new StressedWord(letters, _predictor.Predict(letters), StressSource.Predicted);
    }
}
