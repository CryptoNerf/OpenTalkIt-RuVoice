using TiSpeech.Russian;
using TiSpeech.Russian.Phonetics;
using Xunit;

namespace TiSpeech.Russian.Tests;

/// <summary>
/// Golden transcriptions: each line pins one rule of architecture section 4.3.
/// The IPA marks stress before the stressed vowel (not the syllable).
/// Words absent from the seed lexicon carry their stress as '+' markup, so
/// these tests exercise the phonetics, not the stress guesser.
/// </summary>
public class PhoneticsTests
{
    private static readonly RussianFrontEnd FrontEnd = RussianFrontEnd.CreateDefault();

    private static string Ipa(string text) => FrontEnd.Analyze(text).Ipa;

    [Theory]
    // аканье: [ɐ] in the first pretonic syllable, [ə] further away
    [InlineData("молоко", "məlɐkˈo")]
    [InlineData("хорошо", "xərɐʂˈo")]
    [InlineData("Москва", "mɐskvˈa")]
    // иканье after soft consonants and [j]
    [InlineData("час+ы", "tɕɪsˈɨ")]
    [InlineData("его", "jɪvˈo")]
    [InlineData("сегодня", "sʲɪvˈodnʲə")]
    // е and и after ж ш ц
    [InlineData("жен+а", "ʐɨnˈa")]
    [InlineData("ж+ить", "ʐˈɨtʲ")]
    [InlineData("сердце", "sʲˈertsə")]
    // final devoicing and voicing assimilation
    [InlineData("друг", "drˈuk")]
    [InlineData("л+одка", "lˈotkə")]
    [InlineData("сд+елать", "zdʲˈelətʲ")]
    [InlineData("тв+ой", "tvˈoj")]
    // lexicalised readings
    [InlineData("что", "ʂtˈo")]
    [InlineData("конечно", "kɐnʲˈeʂnə")]
    [InlineData("+учится", "ˈutɕɪtsə")]
    [InlineData("м+ягкий", "mʲˈaxkʲɪj")]
    [InlineData("счастье", "ɕːˈastʲjɪ")]
    [InlineData("солнце", "sˈontsə")]
    [InlineData("здравствуйте", "zdrˈastvujtʲɪ")]
    [InlineData("праздник", "prˈaznʲɪk")]
    // ь and ъ before iotated vowels
    [InlineData("семья", "sʲɪmʲjˈa")]
    [InlineData("подъ+езд", "pɐdjˈest")]
    // ё is always stressed
    [InlineData("ёлка", "jˈolkə")]
    public void Word(string text, string ipa) => Assert.Equal(ipa, Ipa(text));

    [Theory]
    // Prepositions share the word's assimilation and reduction.
    [InlineData("в сад+у", "f sɐdˈu")]
    [InlineData("на стол+е", "nə stɐlʲˈe")]
    [InlineData("к д+ому", "g dˈomu")]
    [InlineData("в игр+е", "v ɨgrʲˈe")]
    [InlineData("с с+ыром", " sˈɨrəm")]
    [InlineData("по-русски", "pɐ rˈuskʲɪ")]     // first pretonic: [ɐ]
    [InlineData("во-перв+ых", "və pʲɪrvˈɨx")]
    // Particles lean on the word before.
    [InlineData("кто-то", "ktˈo tə")]
    [InlineData("сказ+ал бы", "skɐzˈal bɨ")]
    public void PhoneticWord(string text, string ipa) => Assert.Equal(ipa, Ipa(text));

    [Fact]
    public void CliticsCarryNoStress()
    {
        var words = FrontEnd.Analyze("на стол+е").Phrases.Single().Words;
        Assert.Equal(Stress.StressSource.Clitic, words[0].StressSource);
        Assert.DoesNotContain(words[0].Phones, p => p.Stress == StressLevel.Primary);
    }

    [Fact]
    public void AStandaloneCliticIsAnOrdinaryWord()
    {
        // "не" closes the phrase, so it has nothing to lean on and is stressed.
        var words = FrontEnd.Analyze("Конечно не.").Phrases.Single().Words;
        Assert.NotEqual(Stress.StressSource.Clitic, words[^1].StressSource);
        Assert.Contains(words[^1].Phones, p => p.Stress == StressLevel.Primary);
    }
}
