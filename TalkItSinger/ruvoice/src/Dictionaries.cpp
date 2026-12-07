#include "Dictionaries.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>

namespace ruvoice
{
namespace
{
constexpr int maxLetters = 64;
constexpr int headerSize = 4 + 1 + 4 + 4 + 4;

std::vector<uint8_t> inflateRaw (const uint8_t* compressed, size_t size, const char* name)
{
    // .NET's DeflateStream writes raw Deflate, without a zlib header.
    z_stream stream {};
    if (inflateInit2 (&stream, -15) != Z_OK)
        throw std::runtime_error (std::string (name) + ": inflate failed to start");
    std::vector<uint8_t> out (size * 4 + 1024);
    stream.next_in = const_cast<Bytef*> (compressed);
    stream.avail_in = (uInt) size;
    int rc = Z_OK;
    while (rc != Z_STREAM_END)
    {
        if (stream.total_out == out.size())
            out.resize (out.size() * 2);
        stream.next_out = out.data() + stream.total_out;
        stream.avail_out = (uInt) (out.size() - stream.total_out);
        rc = inflate (&stream, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END && ! (rc == Z_BUF_ERROR && stream.avail_out == 0))
        {
            inflateEnd (&stream);
            throw std::runtime_error (std::string (name) + ": damaged data");
        }
    }
    out.resize (stream.total_out);
    inflateEnd (&stream);
    return out;
}

int32_t readInt32 (const std::vector<uint8_t>& d, size_t at)
{
    return (int32_t) ((uint32_t) d[at] | (uint32_t) d[at + 1] << 8 | (uint32_t) d[at + 2] << 16 | (uint32_t) d[at + 3] << 24);
}

/** а..я to 1..32 (ё must already be folded); 0 when a letter has no code or the key is too long. */
int encode (u16v key, uint8_t* codes)
{
    if (key.empty() || key.size() > (size_t) maxLetters)
        return 0;
    for (size_t i = 0; i < key.size(); ++i)
    {
        const auto c = key[i];
        if (c < u'а' || c > u'я')
            return 0;
        codes[i] = (uint8_t) (c - u'а' + 1);
    }
    return (int) key.size();
}

/** Span.SequenceCompareTo: bytes, then length. */
int compare (const uint8_t* a, int aLength, const uint8_t* b, int bLength)
{
    const int common = std::min (aLength, bLength);
    if (common > 0)
        if (const int c = std::memcmp (a, b, (size_t) common); c != 0)
            return c;
    return aLength - bLength;
}

u16 reversed (u16v s)
{
    return u16 (s.rbegin(), s.rend());
}
} // namespace

// --- PrefixTable --------------------------------------------------------

PrefixTable::PrefixTable (const uint8_t* compressed, size_t size, const char* name, const char (&magic)[5], uint8_t version,
                          PayloadLength length)
    : bytes (inflateRaw (compressed, size, name)), payloadLength (std::move (length))
{
    if (bytes.size() < (size_t) headerSize || std::memcmp (bytes.data(), magic, 4) != 0)
        throw std::runtime_error (std::string (name) + " is not a " + magic + " table.");
    if (bytes[4] != version)
        throw std::runtime_error (std::string (name) + " has format version " + std::to_string (bytes[4]));
    entries = readInt32 (bytes, 5);
    const auto blockCount = readInt32 (bytes, 13);
    if (blockCount < 0 || headerSize + 4LL * blockCount > (long long) bytes.size())
        throw std::runtime_error (std::string (name) + " is truncated.");
    blocks.resize ((size_t) blockCount);
    for (int i = 0; i < blockCount; ++i)
        blocks[(size_t) i] = readInt32 (bytes, (size_t) (headerSize + 4 * i));
    dataStart = headerSize + 4 * blockCount;
}

int PrefixTable::blockEnd (size_t block) const
{
    return block + 1 < blocks.size() ? dataStart + blocks[block + 1] : (int) bytes.size();
}

int PrefixTable::find (u16v k) const
{
    uint8_t wanted[maxLetters];
    const int length = encode (k, wanted);
    if (length <= 0)
        return -1;

    // The last block whose first key is <= the key.
    int lo = 0, hi = (int) blocks.size() - 1, block = -1;
    while (lo <= hi)
    {
        const int mid = (int) ((unsigned) (lo + hi) >> 1);
        const int at = dataStart + blocks[(size_t) mid];
        if (compare (&bytes[(size_t) at + 2], bytes[(size_t) at + 1], wanted, length) <= 0)
        {
            block = mid;
            lo = mid + 1;
        }
        else
            hi = mid - 1;
    }
    if (block < 0)
        return -1;

    uint8_t current[maxLetters];
    const int end = blockEnd ((size_t) block);
    int pos = dataStart + blocks[(size_t) block];
    while (pos < end)
    {
        const int shared = bytes[(size_t) pos], suffix = bytes[(size_t) pos + 1];
        if (shared + suffix > maxLetters)
            return -1;
        std::memcpy (current + shared, &bytes[(size_t) pos + 2], (size_t) suffix);
        pos += 2 + suffix;
        const int c = compare (current, shared + suffix, wanted, length);
        if (c == 0)
            return pos;
        if (c > 0)
            return -1;
        pos += payloadLength (bytes, pos);
    }
    return -1;
}

void PrefixTable::forEachKey (const std::function<void (u16v key, int payload)>& visit) const
{
    uint8_t current[maxLetters];
    u16 key;
    for (size_t block = 0; block < blocks.size(); ++block)
    {
        const int end = blockEnd (block);
        int pos = dataStart + blocks[block];
        while (pos < end)
        {
            const int shared = bytes[(size_t) pos], suffix = bytes[(size_t) pos + 1];
            if (shared + suffix > maxLetters)
                return;
            std::memcpy (current + shared, &bytes[(size_t) pos + 2], (size_t) suffix);
            pos += 2 + suffix;
            key.clear();
            for (int i = 0; i < shared + suffix; ++i)
                key.push_back ((char16_t) (u'а' + current[i] - 1));
            visit (key, pos);
            pos += payloadLength (bytes, pos);
        }
    }
}

// --- CompactStressDictionary --------------------------------------------

namespace
{
constexpr uint8_t yoFlag = 0x40, moreFlag = 0x80, indexMask = 0x3F;

u16 apply (u16v letters, StressVariant reading)
{
    u16 word (letters);
    if (reading.yo && word[(size_t) reading.stress] == u'е')
        word[(size_t) reading.stress] = u'ё';
    return word;
}
} // namespace

CompactStressDictionary::CompactStressDictionary (const uint8_t* compressed, size_t size)
    : table (compressed, size, "ru_stress.dict", "RUST", 1, [] (const std::vector<uint8_t>& d, int pos) {
          int length = 1;
          while ((d[(size_t) (pos + length - 1)] & moreFlag) != 0)
              ++length;
          return length;
      })
{
}

std::optional<StressedWord> CompactStressDictionary::find (u16v letters) const
{
    int pos = table.find (key (letters));
    if (pos < 0)
        return std::nullopt;
    const auto& d = table.data();
    std::vector<StressVariant> readings;
    uint8_t b;
    do
    {
        b = d[(size_t) pos++];
        const int stress = b & indexMask;
        if (stress < (int) letters.size())
            readings.push_back ({ stress, (b & yoFlag) != 0 });
    } while ((b & moreFlag) != 0);
    if (readings.empty())
        return std::nullopt;

    const auto first = readings[0];
    StressedWord word { apply (letters, first), first.stress, StressSource::Dictionary, {} };
    if (readings.size() == 1)
        return word;
    word.source = StressSource::Homograph;
    for (size_t r = 1; r < readings.size(); ++r)
        word.alternatives.push_back (mark (apply (letters, readings[r]), readings[r].stress));
    return word;
}

// --- StressLexicon ------------------------------------------------------

StressLexicon::StressLexicon (u16v text, const char* name, StressSource kind) : source (kind)
{
    int lineNumber = 0;
    size_t from = 0;
    while (from <= text.size())
    {
        auto to = text.find (u'\n', from);
        if (to == u16v::npos)
            to = text.size();
        const auto raw = text.substr (from, to - from);
        from = to + 1;
        ++lineNumber;

        auto line = trim (raw);
        if (const auto comment = line.find (u'#'); comment != u16::npos)
            line = trim (u16v (line).substr (0, comment));
        if (line.empty())
            continue;
        const auto eq = line.find (u'=');
        const auto markedText = lower (eq != u16::npos ? trim (u16v (line).substr (eq + 1)) : line);
        const auto entryKey = eq != u16::npos ? key (lower (trim (u16v (line).substr (0, eq)))) : key (markedText);
        auto parsed = parseMarked (markedText);
        if (parsed.stress < 0)
        {
            const auto yo = parsed.letters.rfind (u'ё');
            parsed.stress = yo == u16::npos ? -1 : (int) yo;
        }
        if (parsed.stress < 0 && countVowels (parsed.letters) == 1)
            parsed.stress = (int) std::distance (parsed.letters.begin(),
                                                 std::find_if (parsed.letters.begin(), parsed.letters.end(), isVowel));
        if (parsed.stress < 0)
            throw std::runtime_error (std::string (name) + ", line " + std::to_string (lineNumber) + " has no stress mark.");
        entries[entryKey] = { parsed.letters, parsed.stress };
        if (to == text.size())
            break;
    }
}

std::optional<StressedWord> StressLexicon::find (u16v letters) const
{
    const auto it = entries.find (key (letters));
    if (it == entries.end())
        return std::nullopt;
    // The lexicon restores ё only where the writer left е; if the text
    // already spells the word, its own letters win.
    const auto& e = it->second;
    return StressedWord { e.letters.size() == letters.size() ? e.letters : u16 (letters), e.stress, source, {} };
}

// --- Stress predictors --------------------------------------------------

int predictByRules (u16v letters)
{
    // Suffix → which of its vowels is stressed (0 = first vowel of the
    // suffix, -1 = the vowel before the suffix). Longest suffix first.
    static const std::vector<std::pair<u16, int>> rules {
        { u"ировать", 0 }, { u"ированный", 0 }, { u"ирование", 0 }, { u"ировка", 0 },
        { u"ологический", 2 }, { u"ология", 1 }, { u"ологии", 1 },
        { u"ический", 0 }, { u"ическая", 0 }, { u"ическое", 0 }, { u"ические", 0 }, { u"ического", 0 }, { u"ически", 0 },
        { u"ациями", 0 }, { u"ация", 0 }, { u"ации", 0 }, { u"ацию", 0 }, { u"ацией", 0 },
        { u"ция", -1 }, { u"ции", -1 }, { u"цию", -1 },
        { u"альный", 0 }, { u"альная", 0 }, { u"альное", 0 }, { u"альные", 0 }, { u"ально", 0 },
        { u"ичный", 0 }, { u"ичная", 0 }, { u"ичное", 0 }, { u"ично", 0 },
        { u"ивный", 0 }, { u"ивная", 0 }, { u"ивное", 0 }, { u"ивно", 0 },
        { u"онный", 0 }, { u"онная", 0 }, { u"онное", 0 }, { u"онные", 0 },
        { u"ание", 0 }, { u"ания", 0 }, { u"анию", 0 }, { u"яние", 0 }, { u"ение", 0 }, { u"ения", 0 }, { u"ению", 0 },
        { u"изм", 0 }, { u"изма", 0 }, { u"исты", 0 }, { u"иста", 0 }, { u"ист", 0 },
        { u"тура", 0 }, { u"туры", 0 },
        { u"ость", -1 }, { u"ости", -1 },
    };
    std::vector<int> vowels;
    for (size_t i = 0; i < letters.size(); ++i)
        if (isVowel (letters[i]))
            vowels.push_back ((int) i);
    if (vowels.empty())
        return -1;
    if (vowels.size() == 1)
        return vowels[0];

    for (const auto& [suffix, vowel] : rules)
    {
        if (! endsWith (letters, suffix) || letters.size() == suffix.size())
            continue;
        const int suffixStart = (int) (letters.size() - suffix.size());
        int inSuffix = -1;
        for (size_t v = 0; v < vowels.size(); ++v)
            if (vowels[v] >= suffixStart) { inSuffix = (int) v; break; }
        const int target = inSuffix + vowel;
        if (inSuffix >= 0 && target >= 0 && target < (int) vowels.size())
            return vowels[(size_t) target];
    }
    return vowels[vowels.size() - 2];
}

SuffixStressModel::SuffixStressModel (const uint8_t* compressed, size_t size)
    : table (compressed, size, "ru_suffixes.dict", "RUSX", 1, [] (const std::vector<uint8_t>&, int) { return 1; })
{
}

int SuffixStressModel::predict (u16v letters) const
{
    const auto k = key (letters);
    int fromEnd = 0;
    for (int length = std::min (7, (int) k.size() - 1); length >= 1; --length)
    {
        const int pos = table.find (reversed (u16v (k).substr (k.size() - (size_t) length)));
        if (pos >= 0)
        {
            fromEnd = table.data()[(size_t) pos];
            break;
        }
    }
    if (fromEnd > 0)
    {
        int seen = 0;
        for (int i = (int) letters.size() - 1; i >= 0; --i)
            if (isVowel (letters[(size_t) i]) && ++seen == fromEnd)
                return i;
    }
    return predictByRules (letters);
}

// --- NounLexicon and HomographTable -------------------------------------

NounLexicon::NounLexicon (const uint8_t* compressed, size_t size)
    : table (compressed, size, "ru_nouns.dict", "RUNN", 1, [] (const std::vector<uint8_t>&, int) { return 3; })
{
}

std::optional<NounInfo> NounLexicon::find (u16v letters) const
{
    const int pos = table.find (key (letters));
    if (pos < 0)
        return std::nullopt;
    const auto& d = table.data();
    return NounInfo { (uint16_t) (d[(size_t) pos] | d[(size_t) pos + 1] << 8), d[(size_t) pos + 2] };
}

HomographTable::HomographTable (const uint8_t* compressed, size_t size)
    : table (compressed, size, "ru_homographs.dict", "RUHG", 1,
             [] (const std::vector<uint8_t>& d, int pos) { return 1 + 3 * d[(size_t) pos]; })
{
}

std::optional<std::vector<HomographReading>> HomographTable::find (u16v letters) const
{
    const int pos = table.find (key (letters));
    if (pos < 0)
        return std::nullopt;
    const auto& d = table.data();
    std::vector<HomographReading> readings (d[(size_t) pos]);
    for (size_t r = 0; r < readings.size(); ++r)
    {
        const auto at = (size_t) pos + 1 + 3 * r;
        const StressVariant reading { d[at] & 0x3F, (d[at] & 0x40) != 0 };
        if (reading.stress >= (int) letters.size())
            return std::nullopt;
        readings[r] = { reading, (uint16_t) (d[at + 1] | d[at + 2] << 8) };
    }
    return readings;
}
} // namespace ruvoice
