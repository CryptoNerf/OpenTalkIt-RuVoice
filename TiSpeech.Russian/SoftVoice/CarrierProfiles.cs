using TiSpeech.Russian.Phonetics;

namespace TiSpeech.Russian.SoftVoice;

/// <summary>How a soft consonant is voiced when no vowel follows it.</summary>
public enum PalatalizationStyle
{
    /// <summary>Plain consonant: мать → M AA T.</summary>
    Plain,
    /// <summary>Consonant plus a short glide: мать → M AA T Y.</summary>
    Glide,
}

/// <summary>
/// Maps Russian phones to one native language module's SoftVoice phonemes.
/// The tables are first guesses checked by ear (architecture section 8,
/// phase 0); each choice that is still a guess says so.
/// </summary>
public interface ICarrierProfile
{
    TiLanguage Carrier { get; }
    string Name { get; }
    char PrimaryStressDigit { get; }
    PalatalizationStyle Palatalization { get; }

    /// <summary>Names for <paramref name="phone"/>, given its neighbours in the same word (null at the edges).</summary>
    IReadOnlyList<string> Map(RuPhone phone, RuPhone? previous, RuPhone? next);

    /// <summary>Replacements for carrier-foreign names in spliced English phonemes (e.g. Latin words).</summary>
    IReadOnlyDictionary<string, string> ForeignPhonemeMap { get; }
}

/// <summary>Shared mapping: consonants are the same names in both carriers.</summary>
public abstract class CarrierProfileBase(PalatalizationStyle palatalization) : ICarrierProfile
{
    public abstract TiLanguage Carrier { get; }
    public abstract string Name { get; }
    public char PrimaryStressDigit => '5';
    public PalatalizationStyle Palatalization { get; } = palatalization;
    public virtual IReadOnlyDictionary<string, string> ForeignPhonemeMap { get; } = new Dictionary<string, string>();

    /// <summary>
    /// Replaces the profile's name for some vowels, to compare candidates by
    /// ear (e.g. ы as IX or UH instead of IH). Every value must be a SoftVoice vowel.
    /// </summary>
    public IReadOnlyDictionary<RuPhone, string> VowelOverrides
    {
        get;
        init
        {
            foreach (var (phone, name) in value)
            {
                if (!phone.IsVowel()) throw new ArgumentException($"{phone} is not a vowel.", nameof(VowelOverrides));
                if (!SoftVoiceInventory.IsVowel(name))
                    throw new ArgumentException($"{name} is not a SoftVoice vowel.", nameof(VowelOverrides));
            }
            field = value;
        }
    } = new Dictionary<RuPhone, string>();

    protected abstract string Vowel(RuPhone vowel);
    protected abstract string Velar { get; }
    protected abstract string Rhotic(bool wordInitial);

    public IReadOnlyList<string> Map(RuPhone phone, RuPhone? previous, RuPhone? next)
    {
        var wordInitial = previous is null;
        if (phone.IsVowel()) return [VowelOverrides.TryGetValue(phone, out var chosen) ? chosen : Vowel(phone)];

        var hard = phone.Harden();
        var names = new List<string>(3);
        switch (hard)
        {
            case RuPhone.L:
                // Hard л is velarised: LX after a vowel and not before one (стол, волк);
                // soft ль and л before a vowel are plain L. LX never stands
                // without a vowel in its word: the engine crashes on " LX."
                // (see SoftVoicePhonemeWriter.AdaptForeign).
                var afterVowel = previous is { } before && before.IsVowel();
                var beforeVowel = next is { } after && after.IsVowel();
                names.Add(!phone.IsSoft() && afterVowel && !beforeVowel ? "LX" : "L");
                break;
            case RuPhone.R: names.Add(Rhotic(wordInitial)); break;
            case RuPhone.X: names.Add(Velar); break;
            case RuPhone.Ts: names.Add("T"); names.Add("S"); break;
            case RuPhone.Sh or RuPhone.Shch: names.Add("SH"); break;
            case RuPhone.Zh: names.Add("ZH"); break;
            case RuPhone.Ch: names.Add("CH"); break;
            case RuPhone.J: names.Add("Y"); break;
            default: names.Add(hard.ToString()); break; // P B T D K G F V S Z M N
        }

        // Softness: a glide before a back vowel, as Spanish ñ is N + Y; nothing
        // before a front vowel, whose transitions already carry it. ч needs none.
        var needsGlide = (phone.IsSoft() || phone == RuPhone.Shch) && phone is not (RuPhone.J or RuPhone.Ch);
        if (needsGlide)
        {
            if (next is { } vowel && vowel.IsVowel())
            {
                if (!vowel.IsFrontVowel() && vowel != RuPhone.Y) names.Add("Y");
            }
            else if (Palatalization == PalatalizationStyle.Glide && hard is not RuPhone.L)
                names.Add("Y");
        }
        return names;
    }
}

/// <summary>
/// The alternative carrier, second by ear in phase 0. TISPAN32 retuned the pure vowels AA EH IY OH UW, the
/// trill R~, L/LX/Y and the stops; HH is its [x] (the reading of "j").
/// </summary>
public sealed class SpanishCarrierProfile(PalatalizationStyle palatalization = PalatalizationStyle.Plain)
    : CarrierProfileBase(palatalization)
{
    public override TiLanguage Carrier => TiLanguage.Spanish;
    public override string Name => "Spanish";
    protected override string Velar => "HH";
    protected override string Rhotic(bool wordInitial) => wordInitial ? "R~" : "R";

    protected override string Vowel(RuPhone vowel) => vowel switch
    {
        RuPhone.A => "AA", RuPhone.O => "OH", RuPhone.U => "UW", RuPhone.E => "EH", RuPhone.I => "IY",
        RuPhone.Y => "IH",    // guess: no [ɨ] in either table; IX and UH are the other candidates
        RuPhone.Ah => "AH",   // guess: English [ʌ], untuned by TISPAN32
        RuPhone.Schwa => "AX",
        RuPhone.Ih => "IH",
        _ => throw new ArgumentOutOfRangeException(nameof(vowel)),
    };

    public override IReadOnlyDictionary<string, string> ForeignPhonemeMap { get; } = new Dictionary<string, string>
    {
        ["AE"] = "EH", ["AO"] = "OH",
    };
}

/// <summary>
/// The default carrier, preferred by ear over Spanish in phase 0: English
/// duration rules time stressed and unstressed syllables more like Russian.
/// Its R is [ɹ] and it has no [x] or pure [o]; OH is not a vowel in the English table.
/// </summary>
public sealed class EnglishCarrierProfile(PalatalizationStyle palatalization = PalatalizationStyle.Plain)
    : CarrierProfileBase(palatalization)
{
    public override TiLanguage Carrier => TiLanguage.English;
    public override string Name => "English";
    protected override string Velar => "/H";
    protected override string Rhotic(bool wordInitial) => "R";

    protected override string Vowel(RuPhone vowel) => vowel switch
    {
        RuPhone.A => "AA", RuPhone.O => "AO", RuPhone.U => "UW", RuPhone.E => "EH", RuPhone.I => "IY",
        RuPhone.Y => "IH",    // chosen by ear in phase 0 over IX and UH
        RuPhone.Ah => "AH",   // chosen by ear in phase 0 over AA and AX
        RuPhone.Schwa => "AX", RuPhone.Ih => "IH",
        _ => throw new ArgumentOutOfRangeException(nameof(vowel)),
    };
}
