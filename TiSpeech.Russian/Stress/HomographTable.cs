using TiSpeech.Russian.Grammar;
using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>One reading of a noun homograph and the noun forms it is: "руки" р+уки = nominative/accusative plural.</summary>
/// <param name="Forms">Bit set of (case, number) as in <see cref="NounInfo.Bit"/>; 0 when the reading is not a noun form.</param>
public readonly record struct HomographReading(StressVariant Reading, ushort Forms);

public interface IHomographSource
{
    /// <summary>The readings of a noun homograph (lower case, no marks) in default order, or null.</summary>
    IReadOnlyList<HomographReading>? Find(string letters);
}

/// <summary>
/// Noun homographs whose readings are different case forms, built by
/// tools/BuildStressDict alongside the noun lexicon. Stored as a
/// <see cref="PrefixTable"/> with magic "RUHG"; the payload is a count byte
/// and, per reading, the stress byte of <see cref="CompactStressDictionary"/>
/// (without the continuation bit) and the 16-bit forms set.
/// </summary>
public sealed class HomographTable : IHomographSource
{
    public const string ResourceFile = "ru_homographs.dict";

    private static ReadOnlySpan<byte> Magic => "RUHG"u8;
    private const byte Version = 1;

    private readonly PrefixTable _table;

    private HomographTable(PrefixTable table) => _table = table;

    public int Count => _table.Count;

    public static HomographTable FromResource()
    {
        using var stream = typeof(HomographTable).Assembly.GetManifestResourceStream("TiSpeech.Russian." + ResourceFile)
            ?? throw new FileNotFoundException($"Embedded resource {ResourceFile} is missing.");
        return Load(stream, ResourceFile);
    }

    public static HomographTable Load(Stream compressed, string name) =>
        new(PrefixTable.Load(compressed, name, Magic, Version, (data, pos) => 1 + 3 * data[pos]));

    public IReadOnlyList<HomographReading>? Find(string letters)
    {
        var pos = _table.Find(RussianLetters.Key(letters));
        if (pos < 0) return null;
        var data = _table.Data;
        var readings = new HomographReading[data[pos]];
        for (var r = 0; r < readings.Length; r++)
        {
            var at = pos + 1 + 3 * r;
            var reading = new StressVariant(data[at] & 0x3F, (data[at] & 0x40) != 0);
            if (reading.Stress >= letters.Length) return null;
            readings[r] = new HomographReading(reading, (ushort)(data[at + 1] | data[at + 2] << 8));
        }
        return readings;
    }

    public static void Write(Stream output, IEnumerable<KeyValuePair<string, IReadOnlyList<HomographReading>>> entries) =>
        PrefixTable.Write(output, Magic, Version, entries.Select(e =>
        {
            var payload = new byte[1 + 3 * e.Value.Count];
            payload[0] = (byte)e.Value.Count;
            for (var r = 0; r < e.Value.Count; r++)
            {
                var (reading, forms) = e.Value[r];
                payload[1 + 3 * r] = (byte)(reading.Stress | (reading.Yo ? 0x40 : 0));
                payload[2 + 3 * r] = (byte)forms;
                payload[3 + 3 * r] = (byte)(forms >> 8);
            }
            return (e.Key, payload);
        }));
}

/// <summary>A homograph table loaded on first use; when loading fails, no context is used.</summary>
public sealed class LazyHomographSource(string name, Func<IHomographSource> load) : IHomographSource
{
    private readonly LazyResource<IHomographSource> _source = new(name, load);

    public string Name => _source.Name;
    public bool IsLoaded => _source.IsLoaded;
    public string? LoadError => _source.LoadError;
    public IHomographSource? Source => _source.Value;
    public IReadOnlyList<HomographReading>? Find(string letters) => _source.Value?.Find(letters);
    public Task Preload() => _source.Preload();
}
