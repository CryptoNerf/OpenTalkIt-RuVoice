namespace TiSpeech.Russian.Phonetics;

/// <summary>
/// Unstressed words that lean on a neighbour and form one phonetic word with
/// it, sharing voicing assimilation and vowel reduction.
/// </summary>
public static class Clitics
{
    /// <summary>Prepositions and particles that lean on the next word: "в доме", "не знаю".</summary>
    public static readonly HashSet<string> Proclitics =
    [
        "в", "во", "без", "безо", "до", "за", "из", "изо", "к", "ко", "на", "над", "о", "об", "обо",
        "от", "ото", "по", "под", "подо", "при", "про", "с", "со", "у", "не", "ни",
    ];

    /// <summary>Conjunctions read unstressed but not merged with a neighbour.</summary>
    public static readonly HashSet<string> Unstressed = ["а", "и", "но"];

    /// <summary>Particles that lean on the previous word: "сказал бы", "он же".</summary>
    public static readonly HashSet<string> Enclitics = ["же", "ж", "ли", "ль", "бы", "б"];

    /// <summary>Second parts of hyphenated words that lean on the first: "кто-то", "скажи-ка".</summary>
    public static readonly HashSet<string> HyphenEnclitics = ["то", "либо", "ка", "таки", "де", "с"];
}
