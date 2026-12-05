using System.Buffers.Binary;
using System.IO.Compression;

namespace TiSpeech.Russian.Text;

/// <summary>
/// A sorted table of Russian word forms with a small binary payload each:
/// the storage behind the stress dictionary and the noun lexicon.
///
/// File layout (little endian), compressed as a whole with Deflate:
/// <code>
/// magic (4 bytes), byte version, int32 entries, int32 block size, int32 blocks,
/// int32[blocks] block offsets into the data, byte[] data
/// entry = byte shared-prefix length (0 at a block start), byte suffix length,
///         suffix letter codes (1..32 = а..я, ё folded to е), payload
/// </code>
/// The payload format belongs to the owner, which tells the table how long
/// a payload is. A lookup is a binary search over block starts and a short
/// scan inside one block; nothing is expanded beyond the decompressed bytes.
/// </summary>
internal sealed class PrefixTable
{
    public const int MaxLetters = 64;
    private const int HeaderSize = 4 + 1 + 4 + 4 + 4;

    /// <summary>Length of the payload that starts at <c>data[pos]</c>.</summary>
    public delegate int PayloadLength(byte[] data, int pos);

    private readonly int[] _blocks;
    private readonly int _dataStart;
    private readonly PayloadLength _payloadLength;

    private PrefixTable(byte[] data, int count, int[] blocks, int dataStart, PayloadLength payloadLength)
    {
        Data = data;
        Count = count;
        _blocks = blocks;
        _dataStart = dataStart;
        _payloadLength = payloadLength;
    }

    /// <summary>The decompressed file; payload offsets point into it.</summary>
    public byte[] Data { get; }

    public int Count { get; }

    public static PrefixTable Load(Stream compressed, string name, ReadOnlySpan<byte> magic, byte version,
        PayloadLength payloadLength)
    {
        byte[] data;
        using (var inflate = new DeflateStream(compressed, CompressionMode.Decompress, leaveOpen: true))
        using (var bytes = new MemoryStream())
        {
            inflate.CopyTo(bytes);
            data = bytes.ToArray();
        }
        if (data.Length < HeaderSize || !data.AsSpan(0, 4).SequenceEqual(magic))
            throw new InvalidDataException($"{name} is not a {System.Text.Encoding.ASCII.GetString(magic)} table.");
        if (data[4] != version)
            throw new InvalidDataException($"{name} has format version {data[4]}, expected {version}.");
        var count = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(5));
        var blockCount = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(13));
        if (blockCount < 0 || HeaderSize + 4L * blockCount > data.Length)
            throw new InvalidDataException($"{name} is truncated.");
        var blocks = new int[blockCount];
        for (var i = 0; i < blockCount; i++)
            blocks[i] = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(HeaderSize + 4 * i));
        return new PrefixTable(data, count, blocks, HeaderSize + 4 * blockCount, payloadLength);
    }

    /// <summary>Offset of <paramref name="key"/>'s payload in <see cref="Data"/>, or -1.</summary>
    public int Find(string key)
    {
        Span<byte> codes = stackalloc byte[MaxLetters];
        var length = Encode(key, codes);
        if (length <= 0) return -1;
        ReadOnlySpan<byte> wanted = codes[..length];

        // The last block whose first key is <= the key.
        int lo = 0, hi = _blocks.Length - 1, block = -1;
        while (lo <= hi)
        {
            var mid = (lo + hi) >>> 1;
            var at = _dataStart + _blocks[mid];
            if (Data.AsSpan(at + 2, Data[at + 1]).SequenceCompareTo(wanted) <= 0) { block = mid; lo = mid + 1; }
            else hi = mid - 1;
        }
        if (block < 0) return -1;

        Span<byte> current = stackalloc byte[MaxLetters];
        var end = BlockEnd(block);
        var pos = _dataStart + _blocks[block];
        while (pos < end)
        {
            int shared = Data[pos], suffix = Data[pos + 1];
            Data.AsSpan(pos + 2, suffix).CopyTo(current[shared..]);
            pos += 2 + suffix;
            var compare = current[..(shared + suffix)].SequenceCompareTo(wanted);
            if (compare == 0) return pos;
            if (compare > 0) return -1;
            pos += _payloadLength(Data, pos);
        }
        return -1;
    }

    /// <summary>Every key with its payload offset, in key order.</summary>
    public IEnumerable<(string Key, int Payload)> Entries()
    {
        var current = new char[MaxLetters];
        for (var block = 0; block < _blocks.Length; block++)
        {
            var end = BlockEnd(block);
            var pos = _dataStart + _blocks[block];
            while (pos < end)
            {
                int shared = Data[pos], suffix = Data[pos + 1];
                for (var i = 0; i < suffix; i++) current[shared + i] = (char)('а' + Data[pos + 2 + i] - 1);
                pos += 2 + suffix;
                yield return (new string(current, 0, shared + suffix), pos);
                pos += _payloadLength(Data, pos);
            }
        }
    }

    private int BlockEnd(int block) => block + 1 < _blocks.Length ? _dataStart + _blocks[block + 1] : Data.Length;

    /// <summary>а..я to 1..32 (ё must already be folded); 0 when a letter has no code or the key is too long.</summary>
    public static int Encode(string key, Span<byte> codes)
    {
        if (key.Length == 0 || key.Length > MaxLetters) return 0;
        for (var i = 0; i < key.Length; i++)
        {
            var c = key[i];
            if (c is < 'а' or > 'я') return 0;
            codes[i] = (byte)(c - 'а' + 1);
        }
        return key.Length;
    }

    /// <summary>
    /// Writes a compressed table. Throws on a key the format cannot hold or a
    /// duplicate key, so a bad build fails loudly.
    /// </summary>
    public static void Write(Stream output, ReadOnlySpan<byte> magic, byte version,
        IEnumerable<(string Key, byte[] Payload)> entries, int blockSize = 32)
    {
        ArgumentOutOfRangeException.ThrowIfLessThan(blockSize, 1);
        if (magic.Length != 4) throw new ArgumentException("The magic is 4 bytes.", nameof(magic));
        var sorted = new List<(byte[] Key, byte[] Payload)>();
        foreach (var (key, payload) in entries)
        {
            var codes = new byte[MaxLetters];
            var length = Encode(key, codes);
            if (length == 0)
                throw new ArgumentException($"\"{key}\" cannot be stored: only а..я (ё folded), at most {MaxLetters} letters.");
            sorted.Add((codes[..length], payload));
        }
        sorted.Sort((a, b) => a.Key.AsSpan().SequenceCompareTo(b.Key));
        for (var i = 1; i < sorted.Count; i++)
            if (sorted[i].Key.AsSpan().SequenceEqual(sorted[i - 1].Key))
                throw new ArgumentException("Duplicate key in the table.");

        var data = new MemoryStream();
        var offsets = new List<int>();
        byte[] previous = [];
        for (var i = 0; i < sorted.Count; i++)
        {
            var (key, payload) = sorted[i];
            var shared = 0;
            if (i % blockSize == 0) offsets.Add((int)data.Length);
            else while (shared < key.Length && shared < previous.Length && key[shared] == previous[shared]) shared++;
            data.WriteByte((byte)shared);
            data.WriteByte((byte)(key.Length - shared));
            data.Write(key, shared, key.Length - shared);
            data.Write(payload);
            previous = key;
        }

        using var deflate = new DeflateStream(output, CompressionLevel.SmallestSize, leaveOpen: true);
        Span<byte> header = stackalloc byte[HeaderSize];
        magic.CopyTo(header);
        header[4] = version;
        BinaryPrimitives.WriteInt32LittleEndian(header[5..], sorted.Count);
        BinaryPrimitives.WriteInt32LittleEndian(header[9..], blockSize);
        BinaryPrimitives.WriteInt32LittleEndian(header[13..], offsets.Count);
        deflate.Write(header);
        Span<byte> word = stackalloc byte[4];
        foreach (var offset in offsets)
        {
            BinaryPrimitives.WriteInt32LittleEndian(word, offset);
            deflate.Write(word);
        }
        data.Position = 0;
        data.CopyTo(deflate);
    }
}
