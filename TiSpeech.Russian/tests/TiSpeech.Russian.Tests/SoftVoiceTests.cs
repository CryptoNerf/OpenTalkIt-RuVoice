using TiSpeech.Russian;
using TiSpeech.Russian.Phonetics;
using TiSpeech.Russian.SoftVoice;
using Xunit;

namespace TiSpeech.Russian.Tests;

public class SoftVoiceInventoryTests
{
    [Theory]
    [InlineData("HEH5LOW")]   // "H" alone is not a name: English writes "/H"
    [InlineData("AAXQZ")]     // "X" alone is not a name
    public void ParseRejectsWhatTheEngineRejects(string word) => Assert.Null(SoftVoiceInventory.Parse(word));

    [Theory]
    [InlineData("/HEH5LOW", "/H EH 5 L OW")]
    [InlineData("SHHAA", "S HH AA")]         // an even run of H: S, then HH
    [InlineData("SHAA", "SH AA")]
    [InlineData("HHAA", "HH AA")]
    [InlineData("YUW", "Y UW")]              // YU is in the phoneme tables but not a name the parser knows
    [InlineData("R~IY5", "R~ IY 5")]
    [InlineData("TSAX", "T S AX")]
    public void ParsesLikeTheEngine(string word, string names) =>
        Assert.Equal(names.Split(' '), SoftVoiceInventory.Parse(word));
}

public class FrontEndPhonemeTests
{
    private static readonly RussianFrontEnd FrontEnd = RussianFrontEnd.CreateDefault(new SpanishCarrierProfile());

    [Theory]
    [InlineData("Привет, как дела?", " PRIHVEH5T, KAA5K DIHLAA5.")]   // wh-question falls: '.'
    [InlineData("Ты придёшь?", " TIH5 PRIHDYOH5SH?")]
    [InlineData("Москва — столица России.", " MAHSKVAA5, STAHLIY5TSAX R~AHSIY5IH.")]
    [InlineData("щука", " SHYUW5KAX")]                                 // soft щ before u: a glide
    [InlineData("люк", " LYUW5K")]
    [InlineData("стол", " STOH5LX")]                                   // hard л at the end: LX
    [InlineData("хлеб", " HHLEH5P")]                                   // soft л before е needs no glide
    public void WritesSpanishCarrierPhonemes(string text, string phonemes) =>
        Assert.Equal(phonemes, FrontEnd.TextToPhonemes(text, wordMarks: false).Phonemes);

    [Fact]
    public void WordMarksPointAtTheWordsInTheOriginalText()
    {
        var result = FrontEnd.TextToPhonemes("Привет, как дела?", wordMarks: true);
        Assert.True(result.IsSuccess, result.Message);
        Assert.Equal(" @w0 PRIHVEH5T, @w8 KAA5K @w12 DIHLAA5.", result.Phonemes);
    }

    [Fact]
    public void NumbersAreReadAndMarkedAtTheirPosition()
    {
        var result = FrontEnd.TextToPhonemes("в 1996", wordMarks: true);
        Assert.True(result.IsSuccess, result.Message);
        Assert.StartsWith(" @w0 ", result.Phonemes);
        Assert.Equal(4, result.Phonemes.Split("@w2 ").Length - 1); // тысяча девятьсот девяносто шесть
    }

    [Fact]
    public void EmptyTextIsAnEmptySuccess()
    {
        var result = FrontEnd.TextToPhonemes("  ...  ", wordMarks: false);
        Assert.True(result.IsSuccess);
        Assert.Equal(string.Empty, result.Phonemes);
    }

    [Fact]
    public void EnglishCarrierUsesItsOwnVowels() =>
        Assert.Equal(" MAXLAHKAO5",
            RussianFrontEnd.CreateDefault(new EnglishCarrierProfile()).TextToPhonemes("молоко", false).Phonemes);

    [Fact]
    public void TheDefaultCarrierIsEnglish()
    {
        var frontEnd = RussianFrontEnd.CreateDefault();
        Assert.Equal(TiLanguage.English, frontEnd.CarrierLanguage);
        Assert.Equal(" MAXLAHKAO5", frontEnd.TextToPhonemes("молоко", false).Phonemes);
    }

    [Fact]
    public void VowelOverridesReplaceTheProfilesChoice()
    {
        var carrier = new EnglishCarrierProfile
        {
            VowelOverrides = new Dictionary<RuPhone, string> { [RuPhone.Y] = "IX", [RuPhone.Ah] = "AA" },
        };
        // сыр: ы is IX; Москва: first pre-stress о, [ɐ], is AA.
        Assert.Equal(" SIX5R MAASKVAA5", RussianFrontEnd.CreateDefault(carrier).TextToPhonemes("сыр Москва", false).Phonemes);
    }

    [Theory]
    [InlineData(RuPhone.Y, "S")]   // not a vowel name
    [InlineData(RuPhone.S, "AA")]  // not a vowel phone
    public void VowelOverridesMustBeVowels(RuPhone phone, string name) =>
        Assert.Throws<ArgumentException>(() =>
            new EnglishCarrierProfile { VowelOverrides = new Dictionary<RuPhone, string> { [phone] = name } });

    [Fact]
    public void EveryLetterCombinationWritesParsablePhonemes()
    {
        // Every consonant letter before every vowel letter, with ь and ъ, at
        // the start, middle and end of words: the writer throws on anything
        // the engine would read differently.
        const string consonants = "бвгджзйклмнпрстфхцчшщ";
        const string vowels = "аеёиоуыэюя";
        var words = new List<string>();
        foreach (var c in consonants)
            foreach (var v in vowels)
            {
                words.Add($"{c}{v}");
                words.Add($"а{c}{v}л");
                words.Add($"{v}{c}ь");
                words.Add($"{c}ъ{v}");
                words.Add($"{c}ь{v}т");
            }
        foreach (var chunk in words.Chunk(40))
        {
            var result = FrontEnd.TextToPhonemes(string.Join(' ', chunk), wordMarks: true);
            Assert.True(result.IsSuccess, result.Message);
        }
    }
}
