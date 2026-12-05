using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>One reading of a dictionary form: which letter is stressed, and whether it is ё.</summary>
/// <param name="Stress">Index of the stressed vowel in the form.</param>
/// <param name="Yo">The stressed letter is ё where the key has е.</param>
public readonly record struct StressVariant(int Stress, bool Yo);

/// <summary>
/// The full form dictionary (architecture section 4.2): about a million
/// Russian word forms with their stress, built offline by
/// tools/BuildStressDict from Wiktionary and embedded as a compressed resource.
///
/// Keys are lower-case forms with ё folded to е; each key has one or more
/// readings, the first being the default. A key with several readings is a
/// homograph ("замок": з+амок, зам+ок); <see cref="Find"/> reports it as
/// <see cref="StressSource.Homograph"/> with the other readings attached.
///
/// Stored as a <see cref="PrefixTable"/> with magic "RUST"; the payload is
/// one byte per reading: stressed letter index (bits 0-5) | 0x40 the stressed
/// letter is ё | 0x80 another reading follows.
/// </summary>
public sealed class CompactStressDictionary : IStressSource
{
    public const string ResourceFile = "ru_stress.dict";

    private static ReadOnlySpan<byte> Magic => "RUST"u8;
    private const byte Version = 1;
    private const byte YoFlag = 0x40, MoreFlag = 0x80, IndexMask = 0x3F;

    private readonly PrefixTable _table;

    private CompactStressDictionary(PrefixTable table, string name)
    {
        _table = table;
        Name = name;
    }

    public string Name { get; }

    /// <summary>Number of word forms (keys).</summary>
    public int Count => _table.Count;

    /// <summary>Loads the dictionary bundled with this assembly.</summary>
    public static CompactStressDictionary FromResource()
    {
        using var stream = typeof(CompactStressDictionary).Assembly.GetManifestResourceStream("TiSpeech.Russian." + ResourceFile)
            ?? throw new FileNotFoundException($"Embedded resource {ResourceFile} is missing.");
        return Load(stream, ResourceFile);
    }

    /// <summary>Reads a compressed dictionary as written by <see cref="Write"/>.</summary>
    public static CompactStressDictionary Load(Stream compressed, string name) =>
        new(PrefixTable.Load(compressed, name, Magic, Version, ReadingsLength), name);

    private static int ReadingsLength(byte[] data, int pos)
    {
        var length = 1;
        while ((data[pos + length - 1] & MoreFlag) != 0) length++;
        return length;
    }

    public StressedWord? Find(string letters)
    {
        var readings = Readings(letters);
        if (readings is null) return null;
        var first = readings[0];
        var word = Apply(letters, first);
        if (readings.Count == 1) return new StressedWord(word, first.Stress, StressSource.Dictionary);
        return new StressedWord(word, first.Stress, StressSource.Homograph)
        {
            Alternatives = readings.Skip(1).Select(r => RussianLetters.Mark(Apply(letters, r), r.Stress)).ToList(),
        };
    }

    /// <summary>All readings of <paramref name="letters"/>, default first, or null when the form is not listed.</summary>
    public IReadOnlyList<StressVariant>? Readings(string letters)
    {
        var pos = _table.Find(RussianLetters.Key(letters));
        return pos < 0 ? null : ReadReadings(pos, letters.Length);
    }

    /// <summary>Every key (ё folded) with its readings, in key order.</summary>
    public IEnumerable<(string Key, IReadOnlyList<StressVariant> Readings)> Entries() =>
        _table.Entries().Select(e => (e.Key, (IReadOnlyList<StressVariant>?)ReadReadings(e.Payload, e.Key.Length) ?? []));

    private List<StressVariant>? ReadReadings(int pos, int length)
    {
        var data = _table.Data;
        var readings = new List<StressVariant>(2);
        byte b;
        do
        {
            b = data[pos++];
            var stress = b & IndexMask;
            if (stress < length) readings.Add(new StressVariant(stress, (b & YoFlag) != 0));
        } while ((b & MoreFlag) != 0);
        return readings.Count > 0 ? readings : null;
    }

    private static string Apply(string letters, StressVariant reading)
    {
        if (!reading.Yo || letters[reading.Stress] != 'е') return letters;
        var chars = letters.ToCharArray();
        chars[reading.Stress] = 'ё';
        return new string(chars);
    }

    /// <summary>
    /// Writes a compressed dictionary. Keys are lower-case Cyrillic with ё
    /// folded to е; each reading list is in preference order. Throws on a key
    /// or reading the format cannot hold, so a bad build fails loudly.
    /// </summary>
    public static void Write(Stream output, IEnumerable<KeyValuePair<string, IReadOnlyList<StressVariant>>> entries,
        int blockSize = 32) =>
        PrefixTable.Write(output, Magic, Version, entries.Select(e => (e.Key, Payload(e.Key, e.Value))), blockSize);

    private static byte[] Payload(string key, IReadOnlyList<StressVariant> readings)
    {
        if (readings.Count == 0) throw new ArgumentException($"\"{key}\" has no reading.");
        var payload = new byte[readings.Count];
        for (var r = 0; r < readings.Count; r++)
        {
            var reading = readings[r];
            if (reading.Stress < 0 || reading.Stress >= key.Length || reading.Stress > IndexMask || !RussianLetters.IsVowel(key[reading.Stress]))
                throw new ArgumentException($"\"{key}\": letter {reading.Stress} is not a vowel.");
            if (reading.Yo && key[reading.Stress] != 'е')
                throw new ArgumentException($"\"{key}\": only е can be read as ё.");
            payload[r] = (byte)(reading.Stress | (reading.Yo ? YoFlag : 0) | (r + 1 < readings.Count ? MoreFlag : 0));
        }
        return payload;
    }
}

/// <summary>
/// A stress source loaded on first use (or by <see cref="Preload"/> in the
/// background), so the app starts without waiting for the dictionary. If
/// loading fails the source answers nothing and <see cref="LoadError"/> says
/// why: Russian keeps working on the seed lexicon and the predictor.
/// </summary>
public sealed class LazyStressSource(string name, Func<IStressSource> load) : IStressSource
{
    private readonly LazyResource<IStressSource> _source = new(name, load);

    public string Name => _source.Name;

    /// <summary>Whether loading has finished, successfully or not.</summary>
    public bool IsLoaded => _source.IsLoaded;

    /// <summary>The loaded source, loading it now if needed; null when loading failed.</summary>
    public IStressSource? Source => _source.Value;

    /// <summary>Why loading failed, once it has.</summary>
    public string? LoadError => _source.LoadError;

    public StressedWord? Find(string letters) => Source?.Find(letters);

    /// <summary>Loads the source on a worker thread.</summary>
    public Task Preload() => _source.Preload();
}
