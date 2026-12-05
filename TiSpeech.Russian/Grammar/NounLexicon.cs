using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Grammar;

public enum Case { Nominative, Genitive, Dative, Accusative, Instrumental, Prepositional }

public enum Gender { Masculine, Feminine, Neuter }

[Flags]
public enum NounFlags : byte
{
    None = 0,
    Masculine = 1,
    Feminine = 2,
    Neuter = 4,
    /// <summary>Only has plural forms: ножницы, сутки.</summary>
    PluralOnly = 8,
    Animate = 16,
    Inanimate = 32,
}

/// <summary>
/// What a noun form can be: every (case, number) it is listed under, and the
/// gender and animacy of its lemma(s). Several lemmas with the same form are
/// merged, so the sets are possibilities, not one analysis.
/// </summary>
public readonly record struct NounInfo(ushort Forms, NounFlags Flags)
{
    public static int Bit(Case @case, bool plural) => 1 << ((int)@case * 2 + (plural ? 1 : 0));

    public bool Has(Case @case, bool plural) => (Forms & Bit(@case, plural)) != 0;

    public bool HasSingular => (Forms & 0x555) != 0;

    public bool HasPlural => (Forms & 0xAAA) != 0;

    public bool IsAnimate => Flags.HasFlag(NounFlags.Animate) && !Flags.HasFlag(NounFlags.Inanimate);

    /// <summary>The gender to agree with: the first listed of masculine, feminine, neuter.</summary>
    public Gender Gender =>
        Flags.HasFlag(NounFlags.Masculine) ? Gender.Masculine
        : Flags.HasFlag(NounFlags.Feminine) ? Gender.Feminine
        : Flags.HasFlag(NounFlags.Neuter) ? Gender.Neuter
        : Gender.Masculine;

    public NounInfo Merge(NounInfo other) => new((ushort)(Forms | other.Forms), Flags | other.Flags);
}

public interface INounLexicon
{
    /// <summary>The noun readings of a form (lower case, no marks), or null when it is not a noun form.</summary>
    NounInfo? Find(string letters);
}

/// <summary>
/// Noun forms with case, number, gender and animacy, built by
/// tools/BuildStressDict from Wiktionary's declension tables. Number
/// agreement reads it ("2 книги" → две, "в 5 домах" → пяти).
/// Stored as a <see cref="PrefixTable"/> with magic "RUNN" and a 3-byte
/// payload: the forms bit set (little endian) and the flags.
/// </summary>
public sealed class NounLexicon : INounLexicon
{
    public const string ResourceFile = "ru_nouns.dict";

    private static ReadOnlySpan<byte> Magic => "RUNN"u8;
    private const byte Version = 1;

    private readonly PrefixTable _table;

    private NounLexicon(PrefixTable table) => _table = table;

    public int Count => _table.Count;

    public static NounLexicon FromResource()
    {
        using var stream = typeof(NounLexicon).Assembly.GetManifestResourceStream("TiSpeech.Russian." + ResourceFile)
            ?? throw new FileNotFoundException($"Embedded resource {ResourceFile} is missing.");
        return Load(stream, ResourceFile);
    }

    public static NounLexicon Load(Stream compressed, string name) =>
        new(PrefixTable.Load(compressed, name, Magic, Version, (_, _) => 3));

    public NounInfo? Find(string letters)
    {
        var pos = _table.Find(RussianLetters.Key(letters));
        if (pos < 0) return null;
        var data = _table.Data;
        return new NounInfo((ushort)(data[pos] | data[pos + 1] << 8), (NounFlags)data[pos + 2]);
    }

    public static void Write(Stream output, IEnumerable<KeyValuePair<string, NounInfo>> entries) =>
        PrefixTable.Write(output, Magic, Version, entries.Select(e =>
            (e.Key, new[] { (byte)e.Value.Forms, (byte)(e.Value.Forms >> 8), (byte)e.Value.Flags })));
}

/// <summary>A noun lexicon loaded on first use; when loading fails it knows no nouns.</summary>
public sealed class LazyNounLexicon(string name, Func<INounLexicon> load) : INounLexicon
{
    private readonly LazyResource<INounLexicon> _lexicon = new(name, load);

    public string Name => _lexicon.Name;
    public bool IsLoaded => _lexicon.IsLoaded;
    public string? LoadError => _lexicon.LoadError;
    public INounLexicon? Lexicon => _lexicon.Value;
    public NounInfo? Find(string letters) => _lexicon.Value?.Find(letters);
    public Task Preload() => _lexicon.Preload();
}
