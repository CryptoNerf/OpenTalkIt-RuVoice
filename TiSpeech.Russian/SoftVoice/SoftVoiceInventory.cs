namespace TiSpeech.Russian.SoftVoice;

/// <summary>
/// The SoftVoice phoneme names the engine's parser accepts, and a parser that
/// reads a phoneme word exactly the way the engine does (TalkIt_OSS
/// src/frames.c, sv_phoneme_lookup).
///
/// The names come from the parser's own lists (TIBASE32 0x1c012a68, extracted
/// as phoneme_00..phoneme_3b in TalkIt_OSS data/base_data.c), NOT from the
/// language modules' phoneme definition tables: those also hold entries such
/// as YU, GX and KX that no phoneme string can name.
///
/// Names are read greedily, two characters when the pair is a name: "SH" is
/// one name, "SHH" is S + HH. The writer checks that every word it emits
/// parses back into the names it meant.
/// </summary>
public static class SoftVoiceInventory
{
    /// <summary>Two-character names, as listed for the parser (data/base_data.c).</summary>
    public static readonly HashSet<string> TwoCharacterNames =
    [
        "/H", "/C", "@w", "AA", "AE", "AH", "AO", "AW", "AX", "AY", "CH", "CX", "DH", "DX", "EH", "EY", "ER", "EW",
        "EO", "HH", "IX", "IH", "IM", "IN", "IL", "IY", "IW", "LX", "NX", "OW", "OH", "OY", "OE", "QX", "RX", "R~",
        "SH", "TH", "UH", "UW", "UN", "UM", "UL", "WH", "ZH",
    ];

    /// <summary>One-character names, including punctuation and the stress digits.</summary>
    public const string OneCharacterNames = "\"'()*,-.0123456789:?BCDFGJKLMNPQRSTVWYZ";

    /// <summary>Vowels and diphthongs: the names a stress digit may follow.</summary>
    public static bool IsVowel(string name) => name is "IY" or "IH" or "EH" or "AE" or "AA" or "AH" or "AO" or "UH"
        or "AX" or "IX" or "ER" or "EY" or "AY" or "OY" or "AW" or "OW" or "UW" or "OH";

    public static bool IsName(string name) =>
        TwoCharacterNames.Contains(name) || (name.Length == 1 && OneCharacterNames.Contains(name[0]));

    /// <summary>
    /// Splits one phoneme word (no spaces) into names the way the engine's
    /// parser does, or returns null when part of it is not a name.
    /// </summary>
    public static List<string>? Parse(string word)
    {
        var names = new List<string>();
        var i = 0;
        while (i < word.Length)
        {
            var taken = 1;
            if (i + 1 < word.Length && OffersSecond(word, i) && TwoCharacterNames.Contains(word.Substring(i, 2)))
                taken = 2;
            var name = word.Substring(i, taken);
            if (taken == 1 && !OneCharacterNames.Contains(name[0])) return null;
            names.Add(name);
            i += taken;
        }
        return names;
    }

    /// <summary>
    /// The engine offers the second character to the name lookup unless it
    /// starts an even run of 'H's: that is what makes "SHH" read S + HH.
    /// </summary>
    private static bool OffersSecond(string word, int i)
    {
        if (word[i + 1] != 'H') return true;
        var run = 0;
        for (var k = i + 1; k < word.Length && word[k] == 'H'; k++) run++;
        return run % 2 == 1;
    }
}
