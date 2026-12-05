using System.Reflection;
using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>
/// Word forms with their stress, keyed by the form with ё folded to е, so a
/// lookup also restores ё ("еще" → "ещё").
///
/// Text format, one form per line, '+' before the stressed vowel:
/// <code>
/// # comment
/// мол+око
/// ещ+ё
/// </code>
/// A line may also be "key=value" when the key differs from the stressed
/// spelling. Forms with ё need no '+': ё is the stress.
///
/// This class backs both the bundled seed lexicon and a user's own word list.
/// The full form dictionary (millions of forms, architecture section 4.2)
/// will be a compact binary file behind the same <see cref="IStressSource"/>.
/// </summary>
public sealed class StressLexicon : IStressSource
{
    private readonly Dictionary<string, (string Letters, int Stress)> _entries = new(StringComparer.Ordinal);

    public StressLexicon(string name, StressSource source)
    {
        Name = name;
        Source = source;
    }

    public string Name { get; }
    public StressSource Source { get; }
    public int Count => _entries.Count;

    public static StressLexicon Parse(string text, string name, StressSource source)
    {
        var lexicon = new StressLexicon(name, source);
        var lineNumber = 0;
        foreach (var raw in text.Split('\n'))
        {
            lineNumber++;
            var line = raw.Trim();
            var comment = line.IndexOf('#');
            if (comment >= 0) line = line[..comment].Trim();
            if (line.Length == 0) continue;
            var eq = line.IndexOf('=');
            var marked = Lower(eq >= 0 ? line[(eq + 1)..].Trim() : line);
            var key = eq >= 0 ? RussianLetters.Key(Lower(line[..eq].Trim())) : RussianLetters.Key(marked);
            var (letters, stress) = RussianLetters.ParseMarked(marked);
            if (stress < 0) stress = letters.LastIndexOf('ё');
            if (stress < 0 && RussianLetters.CountVowels(letters) == 1)
                stress = letters.IndexOf(letters.First(RussianLetters.IsVowel));
            if (stress < 0)
                throw new FormatException($"{name}, line {lineNumber}: \"{raw.Trim()}\" has no stress mark.");
            lexicon._entries[key] = (letters, stress);
        }
        return lexicon;
    }

    /// <summary>Loads a lexicon bundled as an embedded resource of this assembly.</summary>
    public static StressLexicon FromResource(string fileName, StressSource source)
    {
        var assembly = typeof(StressLexicon).GetTypeInfo().Assembly;
        using var stream = assembly.GetManifestResourceStream("TiSpeech.Russian." + fileName)
            ?? throw new FileNotFoundException($"Embedded resource {fileName} is missing.");
        using var reader = new StreamReader(stream, System.Text.Encoding.UTF8);
        return Parse(reader.ReadToEnd(), fileName, source);
    }

    public void Add(string marked)
    {
        var (letters, stress) = RussianLetters.ParseMarked(Lower(marked));
        if (stress < 0) stress = letters.LastIndexOf('ё');
        if (stress < 0) throw new ArgumentException($"\"{marked}\" has no stress mark.", nameof(marked));
        _entries[RussianLetters.Key(letters)] = (letters, stress);
    }

    public StressedWord? Find(string letters)
    {
        if (!_entries.TryGetValue(RussianLetters.Key(letters), out var entry)) return null;
        // The lexicon restores ё only where the writer left е; if the text
        // already spells the word, its own letters win.
        return new StressedWord(entry.Letters.Length == letters.Length ? entry.Letters : letters, entry.Stress, Source);
    }

    private static string Lower(string s) => string.Concat(s.Select(RussianLetters.ToLower));
}
