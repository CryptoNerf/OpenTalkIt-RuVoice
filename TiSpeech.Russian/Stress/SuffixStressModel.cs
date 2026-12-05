using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>Guesses the stress of a word no dictionary knows.</summary>
public interface IStressPredictor
{
    /// <summary>Index of the stressed vowel in <paramref name="letters"/> (lower case, at least two vowels).</summary>
    int Predict(string letters);
}

/// <summary>The hand-written suffix rules of <see cref="StressPredictor"/>.</summary>
public sealed class RuleStressPredictor : IStressPredictor
{
    public static RuleStressPredictor Instance { get; } = new();
    public int Predict(string letters) => StressPredictor.Predict(letters);
}

/// <summary>
/// Stress learned from the form dictionary (architecture section 4.2, step 6):
/// for word endings of up to <see cref="MaxSuffix"/> letters, which vowel
/// counted from the end is most often stressed. The longest known ending of
/// a word decides. Built by tools/BuildStressDict; stored as a
/// <see cref="PrefixTable"/> with magic "RUSX", keyed by the reversed ending,
/// with a one-byte payload: the stressed vowel counted from the end (1 = last).
/// Only endings whose answer differs from their shorter ending's are stored.
/// </summary>
public sealed class SuffixStressModel : IStressPredictor
{
    public const string ResourceFile = "ru_suffixes.dict";
    public const int MaxSuffix = 7;

    private static ReadOnlySpan<byte> Magic => "RUSX"u8;
    private const byte Version = 1;

    private readonly PrefixTable _table;

    private SuffixStressModel(PrefixTable table) => _table = table;

    public int Count => _table.Count;

    public static SuffixStressModel FromResource()
    {
        using var stream = typeof(SuffixStressModel).Assembly.GetManifestResourceStream("TiSpeech.Russian." + ResourceFile)
            ?? throw new FileNotFoundException($"Embedded resource {ResourceFile} is missing.");
        return Load(stream, ResourceFile);
    }

    public static SuffixStressModel Load(Stream compressed, string name) =>
        new(PrefixTable.Load(compressed, name, Magic, Version, (_, _) => 1));

    /// <summary>The stressed vowel counted from the end (1 = last) for the word's longest known ending, or 0.</summary>
    public int VowelFromEnd(string letters)
    {
        var key = RussianLetters.Key(letters);
        for (var length = Math.Min(MaxSuffix, key.Length - 1); length >= 1; length--)
        {
            var pos = _table.Find(Reverse(key[^length..]));
            if (pos >= 0) return _table.Data[pos];
        }
        return 0;
    }

    public int Predict(string letters)
    {
        var fromEnd = VowelFromEnd(letters);
        if (fromEnd > 0)
        {
            var seen = 0;
            for (var i = letters.Length - 1; i >= 0; i--)
                if (RussianLetters.IsVowel(letters[i]) && ++seen == fromEnd) return i;
        }
        return StressPredictor.Predict(letters);
    }

    public static string Reverse(string s)
    {
        var chars = s.ToCharArray();
        Array.Reverse(chars);
        return new string(chars);
    }

    /// <summary>Writes a model: reversed ending → stressed vowel from the end.</summary>
    public static void Write(Stream output, IEnumerable<KeyValuePair<string, byte>> reversedEndings) =>
        PrefixTable.Write(output, Magic, Version, reversedEndings.Select(e => (e.Key, new[] { e.Value })));
}

/// <summary>A predictor loaded on first use; the rules answer until it is, and if loading fails.</summary>
public sealed class LazyStressPredictor(string name, Func<IStressPredictor> load) : IStressPredictor
{
    private readonly LazyResource<IStressPredictor> _model = new(name, load);

    public string Name => _model.Name;
    public bool IsLoaded => _model.IsLoaded;
    public string? LoadError => _model.LoadError;
    public IStressPredictor? Model => _model.Value;
    public int Predict(string letters) => (_model.Value ?? RuleStressPredictor.Instance).Predict(letters);
    public Task Preload() => _model.Preload();
}
