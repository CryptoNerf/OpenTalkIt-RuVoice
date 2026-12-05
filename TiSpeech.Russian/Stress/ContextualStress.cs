using TiSpeech.Russian.Grammar;
using TiSpeech.Russian.Text;

namespace TiSpeech.Russian.Stress;

/// <summary>
/// Chooses between the readings of a noun homograph from the words before it
/// (architecture section 4.2, step 3). Each cue says which noun forms are
/// expected; the reading that is such a form wins.
/// <list type="bullet">
/// <item>A preposition, possibly with modifiers in between: "из руки" → рук+и
/// (genitive), "на руки" → р+уки (accusative plural).</item>
/// <item>A quantity word: "нет воды", "много места" → genitive.</item>
/// <item>An agreeing modifier: "мои руки" → plural, "моей руки" → singular.</item>
/// <item>A noun right before, which takes a genitive attribute: "центр города" → г+орода.</item>
/// </list>
/// Without a cue the dictionary's default reading stays.
/// </summary>
public static class ContextualStress
{
    private const ushort Singular = 0x555, Plural = 0xAAA;

    private static ushort Forms(Case @case) => (ushort)(NounInfo.Bit(@case, false) | NounInfo.Bit(@case, true));

    private static readonly HashSet<string> Quantities =
        ["много", "мало", "немного", "немало", "несколько", "сколько", "столько", "нет", "нету", "ни", "полно", "много-много"];

    /// <summary>Words that say nothing about the number of the noun after them.</summary>
    private static readonly HashSet<string> Neutral = ["его", "её", "ее", "их", "им", "это", "что", "как", "так", "уже", "ещё", "еще", "очень"];

    private static readonly HashSet<string> PluralDeterminers =
        ["мои", "твои", "свои", "наши", "ваши", "эти", "те", "все", "какие", "такие", "другие", "сами", "одни", "чьи"];

    private static readonly HashSet<string> SingularDeterminers =
    [
        "мой", "моя", "моё", "мое", "моей", "моего", "моему", "моим", "моём", "мою",
        "твой", "твоя", "твоё", "твое", "твоей", "твоего", "твоему", "твоим", "твоём", "твою",
        "свой", "своя", "своё", "свое", "своей", "своего", "своему", "своим", "своём", "свою",
        "наш", "наша", "наше", "нашей", "нашего", "нашему", "нашим", "нашем", "нашу",
        "ваш", "ваша", "ваше", "вашей", "вашего", "вашему", "вашим", "вашем", "вашу",
        "этот", "эта", "этой", "этого", "этому", "этим", "этом", "эту", "тот", "та", "той", "того", "тому", "тем", "том", "ту",
        "весь", "вся", "всей", "всего", "всему", "всем", "всём", "всю", "один", "одна", "одной", "одного", "одному", "одну",
        "каждый", "каждая", "каждой", "каждого", "каждому", "каждую", "каждом",
    ];

    private static readonly string[] PluralEndings = ["ые", "ие", "ых", "их", "ыми", "ими"];
    private static readonly string[] SingularEndings = ["ый", "ий", "ой", "ей", "ая", "яя", "ое", "ее", "ого", "его", "ому", "ему", "ую", "юю", "ым", "ом", "ем"];

    /// <summary>
    /// The noun forms the context expects at <paramref name="index"/>, as a
    /// (case, number) bit set; 0 when the words before give no cue.
    /// </summary>
    public static ushort Expected(IReadOnlyList<string> words, int index, INounLexicon? nouns)
    {
        // A preposition or quantity word, over at most two modifiers.
        for (var k = index - 1; k >= 0 && k >= index - 3; k--)
        {
            var word = words[k];
            if (Prepositions.Governs(word) is { } cases) return cases.Aggregate((ushort)0, (m, c) => (ushort)(m | Forms(c)));
            if (Quantities.Contains(word)) return Forms(Case.Genitive);
            if (!IsModifier(word)) break;
        }
        if (index == 0) return 0;
        var previous = words[index - 1];
        if (Neutral.Contains(previous)) return 0;
        if (PluralDeterminers.Contains(previous)) return Plural;
        if (SingularDeterminers.Contains(previous)) return Singular;
        if (previous.Length > 3 && PluralEndings.Any(previous.EndsWith)) return Plural;
        if (previous.Length > 3 && SingularEndings.Any(previous.EndsWith)) return Singular;
        if (nouns?.Find(previous) is not null) return Forms(Case.Genitive);
        return 0;
    }

    private static bool IsModifier(string word) =>
        PluralDeterminers.Contains(word) || SingularDeterminers.Contains(word)
        || (word.Length > 3 && (PluralEndings.Any(word.EndsWith) || SingularEndings.Any(word.EndsWith)));

    /// <summary>
    /// The reading to use: the current one if it fits <paramref name="expected"/>,
    /// else the first reading that does; null to keep the current one.
    /// </summary>
    public static StressedWord? Choose(StressedWord current, IReadOnlyList<HomographReading> readings, ushort expected)
    {
        if (expected == 0) return null;
        var fitting = readings.Where(r => (r.Forms & expected) != 0).ToList();
        if (fitting.Count == 0 || fitting.Count == readings.Count) return null;
        if (fitting.Any(r => r.Reading.Stress == current.Stress)) return null;
        var chosen = fitting[0].Reading;
        var letters = current.Letters;
        // ё the dictionary restored for the other reading goes back to е.
        if (current.Stress >= 0 && letters[current.Stress] == 'ё')
            letters = letters[..current.Stress] + 'е' + letters[(current.Stress + 1)..];
        if (chosen.Yo && letters[chosen.Stress] == 'е')
            letters = letters[..chosen.Stress] + 'ё' + letters[(chosen.Stress + 1)..];
        return new StressedWord(letters, chosen.Stress, StressSource.Context);
    }
}
