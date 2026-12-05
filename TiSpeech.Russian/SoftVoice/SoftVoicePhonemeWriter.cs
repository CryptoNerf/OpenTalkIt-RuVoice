using TiSpeech.Russian.Phonetics;

namespace TiSpeech.Russian.SoftVoice;

/// <summary>
/// Writes SoftVoice phoneme words. Every word it returns is checked against
/// the engine's own name parser (<see cref="SoftVoiceInventory.Parse"/>), so
/// a mapping mistake surfaces here as an exception rather than as the native
/// engine's TISPEECH_E_BADPARAM or, worse, a different phoneme than meant.
/// </summary>
public static class SoftVoicePhonemeWriter
{
    /// <summary>The phonemes of one Russian word, stress digit after the stressed vowel.</summary>
    public static string WriteWord(IReadOnlyList<PhoneToken> phones, ICarrierProfile carrier)
    {
        var names = new List<string>();
        for (var i = 0; i < phones.Count; i++)
        {
            RuPhone? previous = i > 0 ? phones[i - 1].Phone : null;
            RuPhone? next = i + 1 < phones.Count ? phones[i + 1].Phone : null;
            names.AddRange(carrier.Map(phones[i].Phone, previous, next));
            if (phones[i].Stress == StressLevel.Primary) names.Add(carrier.PrimaryStressDigit.ToString());
        }
        return Join(names);
    }

    /// <summary>
    /// English phonemes for a Latin word, adapted to <paramref name="carrier"/>.
    /// Returns null when the input contains something that is not a phoneme
    /// word (the caller then skips the word with a warning).
    /// </summary>
    public static string? AdaptForeign(string phonemes, ICarrierProfile carrier)
    {
        var words = new List<string>();
        foreach (var word in phonemes.Split(' ', StringSplitOptions.RemoveEmptyEntries))
        {
            if (word.StartsWith('@')) continue; // word marks of the foreign text mean nothing here
            var names = SoftVoiceInventory.Parse(word)?
                .Select(n => carrier.ForeignPhonemeMap.TryGetValue(n, out var r) ? r : n).ToList();
            if (names is null) return null;
            // TalkIt_OSS crashes (SIGSEGV) on a word made of LX or RX alone
            // before punctuation, e.g. " LX." or " AA5 RX."; without a vowel in
            // the word, use the plain liquids instead.
            if (!names.Any(SoftVoiceInventory.IsVowel))
                names = names.Select(n => n switch { "LX" => "L", "RX" => "R", _ => n }).ToList();
            words.Add(Join(names));
        }
        return string.Join(' ', words);
    }

    private static string Join(List<string> names)
    {
        var word = string.Concat(names);
        var parsed = SoftVoiceInventory.Parse(word);
        if (parsed is null || !parsed.SequenceEqual(names))
            throw new InvalidOperationException(
                $"The phoneme word \"{word}\" would not read back as {string.Join(' ', names)}; " +
                $"the engine parses it as {(parsed is null ? "invalid" : string.Join(' ', parsed))}.");
        return word;
    }
}
