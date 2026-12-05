namespace TiSpeech.Russian.Phonetics;

/// <summary>
/// Russian phones, close to IPA. This is the front end's own representation:
/// the linguistics (stress, reduction, assimilation) works on these, and only
/// the last step maps them to a carrier's SoftVoice phonemes.
/// </summary>
public enum RuPhone : byte
{
    // Vowels. A O U E I Y occur stressed (and U I Y unstressed too);
    // Ah, Schwa and Ih are the products of reduction.
    A, O, U, E, I,
    /// <summary>ы, [ɨ].</summary>
    Y,
    /// <summary>[ɐ]: first pretonic syllable and word start after a hard consonant.</summary>
    Ah,
    /// <summary>[ə]: other unstressed syllables after a hard consonant.</summary>
    Schwa,
    /// <summary>[ɪ]: unstressed after a soft consonant (иканье).</summary>
    Ih,

    // Paired consonants, hard then soft.
    P, Pj, B, Bj, T, Tj, D, Dj, K, Kj, G, Gj, F, Fj, V, Vj, S, Sj, Z, Zj,
    M, Mj, N, Nj, L, Lj, R, Rj, X, Xj,

    // Unpaired consonants.
    /// <summary>ш [ʂ], always hard.</summary>
    Sh,
    /// <summary>ж [ʐ], always hard.</summary>
    Zh,
    /// <summary>ц [ts], always hard.</summary>
    Ts,
    /// <summary>ч [tɕ], always soft.</summary>
    Ch,
    /// <summary>щ [ɕː], always soft.</summary>
    Shch,
    /// <summary>й [j].</summary>
    J,
}

public enum StressLevel : byte { None, Primary }

/// <summary>One phone of the output, tagged with the word it belongs to.</summary>
public readonly record struct PhoneToken(RuPhone Phone, StressLevel Stress, int Word);

public static class RuPhones
{
    public static bool IsVowel(this RuPhone p) => p <= RuPhone.Ih;

    /// <summary>Front vowels, before which a soft consonant needs no glide.</summary>
    public static bool IsFrontVowel(this RuPhone p) => p is RuPhone.E or RuPhone.I or RuPhone.Ih;

    public static bool IsSoft(this RuPhone p) =>
        p is RuPhone.Pj or RuPhone.Bj or RuPhone.Tj or RuPhone.Dj or RuPhone.Kj or RuPhone.Gj or RuPhone.Fj
            or RuPhone.Vj or RuPhone.Sj or RuPhone.Zj or RuPhone.Mj or RuPhone.Nj or RuPhone.Lj or RuPhone.Rj
            or RuPhone.Xj or RuPhone.Ch or RuPhone.Shch or RuPhone.J;

    /// <summary>Consonants with a hard/soft pair: the soft one is the next enum value.</summary>
    public static bool IsPairedHard(this RuPhone p) => p is >= RuPhone.P and <= RuPhone.Xj && (p - RuPhone.P) % 2 == 0;

    public static RuPhone Soften(this RuPhone p) => p.IsPairedHard() ? p + 1 : p;

    public static RuPhone Harden(this RuPhone p) =>
        p is >= RuPhone.P and <= RuPhone.Xj && (p - RuPhone.P) % 2 == 1 ? p - 1 : p;

    /// <summary>ж ш ц: never soft, and they turn a following и into ы.</summary>
    public static bool IsHardOnly(this RuPhone p) => p is RuPhone.Zh or RuPhone.Sh or RuPhone.Ts;

    public static bool IsObstruent(this RuPhone p) =>
        Harden(p) is RuPhone.P or RuPhone.B or RuPhone.T or RuPhone.D or RuPhone.K or RuPhone.G or RuPhone.F
            or RuPhone.V or RuPhone.S or RuPhone.Z or RuPhone.X
        || p is RuPhone.Sh or RuPhone.Zh or RuPhone.Ts or RuPhone.Ch or RuPhone.Shch;

    public static bool IsVoicedObstruent(this RuPhone p) =>
        Harden(p) is RuPhone.B or RuPhone.D or RuPhone.G or RuPhone.V or RuPhone.Z || p is RuPhone.Zh;

    /// <summary>The voiceless partner of a voiced obstruent, or the phone itself.</summary>
    public static RuPhone Devoice(this RuPhone p)
    {
        if (p == RuPhone.Zh) return RuPhone.Sh;
        var soft = p.IsSoft();
        var hard = Harden(p) switch
        {
            RuPhone.B => RuPhone.P, RuPhone.D => RuPhone.T, RuPhone.G => RuPhone.K,
            RuPhone.V => RuPhone.F, RuPhone.Z => RuPhone.S, var other => other,
        };
        return hard == Harden(p) ? p : soft ? hard.Soften() : hard;
    }

    /// <summary>The voiced partner of a voiceless obstruent, or the phone itself.</summary>
    public static RuPhone Voice(this RuPhone p)
    {
        if (p == RuPhone.Sh) return RuPhone.Zh;
        var soft = p.IsSoft();
        var hard = Harden(p) switch
        {
            RuPhone.P => RuPhone.B, RuPhone.T => RuPhone.D, RuPhone.K => RuPhone.G,
            RuPhone.F => RuPhone.V, RuPhone.S => RuPhone.Z, var other => other,
        };
        return hard == Harden(p) ? p : soft ? hard.Soften() : hard;
    }

    /// <summary>IPA, for the analysis view and test messages.</summary>
    public static string ToIpa(this RuPhone p) => p switch
    {
        RuPhone.A => "a", RuPhone.O => "o", RuPhone.U => "u", RuPhone.E => "e", RuPhone.I => "i",
        RuPhone.Y => "ɨ", RuPhone.Ah => "ɐ", RuPhone.Schwa => "ə", RuPhone.Ih => "ɪ",
        RuPhone.Sh => "ʂ", RuPhone.Zh => "ʐ", RuPhone.Ts => "ts", RuPhone.Ch => "tɕ", RuPhone.Shch => "ɕː",
        RuPhone.J => "j", RuPhone.X => "x", RuPhone.Xj => "xʲ",
        _ when p.IsSoft() => Harden(p).ToString().ToLowerInvariant() + "ʲ",
        _ => p.ToString().ToLowerInvariant(),
    };

    public static string ToIpa(IEnumerable<PhoneToken> phones) =>
        string.Concat(phones.Select(t => (t.Stress == StressLevel.Primary ? "ˈ" : "") + t.Phone.ToIpa()));
}
