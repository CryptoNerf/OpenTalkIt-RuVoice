namespace TiSpeech.Russian.Grammar;

/// <summary>The cases Russian prepositions (and a few words that act like them) govern.</summary>
public static class Prepositions
{
    private static readonly Dictionary<string, Case[]> Map = Build();

    private static Dictionary<string, Case[]> Build()
    {
        var map = new Dictionary<string, Case[]>(StringComparer.Ordinal);
        foreach (var p in new[] { "в", "во", "на" }) map[p] = [Case.Prepositional, Case.Accusative];
        foreach (var p in new[] { "о", "об", "обо", "при" }) map[p] = [Case.Prepositional];
        foreach (var p in new[] { "к", "ко", "благодаря", "согласно", "навстречу", "вопреки" }) map[p] = [Case.Dative];
        map["по"] = [Case.Dative, Case.Accusative];
        foreach (var p in new[] { "с", "со" }) map[p] = [Case.Genitive, Case.Instrumental, Case.Accusative];
        foreach (var p in new[] { "за", "под", "подо" }) map[p] = [Case.Accusative, Case.Instrumental];
        foreach (var p in new[] { "над", "надо", "перед", "передо", "между" }) map[p] = [Case.Instrumental];
        foreach (var p in new[] { "про", "через", "сквозь", "спустя" }) map[p] = [Case.Accusative];
        foreach (var p in new[] { "из", "изо", "до", "от", "ото", "у", "без", "безо", "для", "около", "после", "кроме",
                     "вместо", "возле", "среди", "против", "вокруг", "мимо", "ради", "свыше", "более", "менее",
                     "больше", "меньше", "нет", "порядка", "старше", "младше", "выше", "ниже", "дороже", "дешевле" })
            map[p] = [Case.Genitive];
        return map;
    }

    /// <summary>The cases <paramref name="word"/> governs, most likely first, or null when it is no preposition.</summary>
    public static Case[]? Governs(string word) => Map.GetValueOrDefault(word);

    public static IEnumerable<string> All => Map.Keys;
}
