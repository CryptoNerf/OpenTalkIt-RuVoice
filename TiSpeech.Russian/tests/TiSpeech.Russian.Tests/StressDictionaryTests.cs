using TiSpeech.Russian.Phonetics;
using TiSpeech.Russian.SoftVoice;
using TiSpeech.Russian.Stress;
using TiSpeech.Russian.Text;
using Xunit;

namespace TiSpeech.Russian.Tests;

/// <summary>The compact form dictionary: its file format, and the bundled Wiktionary build.</summary>
public class StressDictionaryTests
{
    private static CompactStressDictionary Build(int blockSize, params (string Key, StressVariant[] Readings)[] entries)
    {
        using var stream = new MemoryStream();
        CompactStressDictionary.Write(stream,
            entries.Select(e => new KeyValuePair<string, IReadOnlyList<StressVariant>>(e.Key, e.Readings)), blockSize);
        stream.Position = 0;
        return CompactStressDictionary.Load(stream, "test");
    }

    private static readonly (string, StressVariant[])[] Small =
    [
        ("молоко", [new(5, false)]),
        ("замок", [new(3, false), new(1, false)]),
        ("елка", [new(0, true)]),
        ("все", [new(2, false), new(2, true)]),
        ("абажур", [new(4, false)]),
        ("ящик", [new(0, false)]),
        ("мол", [new(1, false)]),
    ];

    [Theory]
    [InlineData(1)]
    [InlineData(2)]
    [InlineData(32)]
    public void RoundTripsAtAnyBlockSize(int blockSize)
    {
        var dictionary = Build(blockSize, Small);
        Assert.Equal(7, dictionary.Count);
        Assert.Equal("молок+о", dictionary.Find("молоко")!.Marked);
        Assert.Equal("+ёлка", dictionary.Find("елка")!.Marked);       // ё restored
        Assert.Equal("+ящик", dictionary.Find("ящик")!.Marked);       // the last key
        Assert.Equal("абаж+ур", dictionary.Find("абажур")!.Marked);   // the first key
        Assert.Equal("м+ол", dictionary.Find("мол")!.Marked);         // a prefix of another key
        Assert.Null(dictionary.Find("молок"));
        Assert.Null(dictionary.Find("аа"));                            // before the first key
        Assert.Null(dictionary.Find("яя"));                            // after the last key
        Assert.Null(dictionary.Find("milk"));
        Assert.Equal(Small.Select(e => e.Item1).Order(StringComparer.Ordinal), dictionary.Entries().Select(e => e.Key));
    }

    [Fact]
    public void SeveralReadingsAreAHomographWithTheFirstAsDefault()
    {
        var found = Build(32, Small).Find("замок")!;
        Assert.Equal(StressSource.Homograph, found.Source);
        Assert.Equal("зам+ок", found.Marked);
        Assert.Equal(["з+амок"], found.Alternatives);

        var all = Build(32, Small).Find("все")!;
        Assert.Equal("вс+е", all.Marked);
        Assert.Equal(["вс+ё"], all.Alternatives);
    }

    [Fact]
    public void TheTextsOwnYoIsKept() =>
        Assert.Equal("вс+ё", Build(32, Small).Find("всё")!.Marked);

    [Theory]
    [InlineData("молоко", 0)]    // м is not a vowel
    [InlineData("молоко", 9)]    // past the end
    [InlineData("milk", 1)]      // not Cyrillic
    [InlineData("ёлка", 0)]      // keys fold ё to е
    public void WriteRejectsWhatItCannotStore(string key, int stress) =>
        Assert.Throws<ArgumentException>(() => Build(32, (key, [new StressVariant(stress, false)])));

    [Fact]
    public void WriteRejectsDuplicates() =>
        Assert.Throws<ArgumentException>(() => Build(32, ("мама", [new(1, false)]), ("мама", [new(3, false)])));

    [Fact]
    public void LoadRejectsOtherFiles()
    {
        using var stream = new MemoryStream();
        using (var deflate = new System.IO.Compression.DeflateStream(stream, System.IO.Compression.CompressionLevel.Fastest, true))
            deflate.Write("NOPE and more bytes"u8);
        stream.Position = 0;
        Assert.Throws<InvalidDataException>(() => CompactStressDictionary.Load(stream, "bad"));
    }

    [Fact]
    public void AFailedLoadLeavesRussianWorkingAndSaysSo()
    {
        var broken = new LazyStressSource("broken.dict", () => throw new InvalidDataException("damaged"));
        var frontEnd = new RussianFrontEnd(new RussianFrontEndOptions { Dictionaries = [broken] });
        var analysis = frontEnd.Analyze("молоко");
        Assert.Contains('+', analysis.StressedText);                    // the predictor still answers
        Assert.Contains(analysis.Warnings, w => w.Contains("damaged"));
        Assert.True(frontEnd.TextToPhonemes("молоко", false).IsSuccess);
    }

    // The bundled build.

    private static CompactStressDictionary Bundled => (CompactStressDictionary)RussianFrontEnd.FullDictionary.Source!;

    [Fact]
    public void TheBundledDictionaryLoads()
    {
        Assert.True(Bundled.Count > 900_000, $"{Bundled.Count} forms");
        Assert.Null(RussianFrontEnd.FullDictionary.LoadError);
    }

    [Theory]
    [InlineData("программирование", "программ+ирование")]
    [InlineData("достопримечательностями", "достопримеч+ательностями")]
    [InlineData("елками", "+ёлками")]
    [InlineData("звонит", "звон+ит")]
    [InlineData("красивее", "крас+ивее")]
    [InlineData("договоримся", "договор+имся")]
    [InlineData("темно", "темн+о")]                 // not "тёмно" from "тёмно-синий"
    [InlineData("чем", "ч+ем")]
    public void BundledDictionaryKnowsInflectedForms(string word, string marked) =>
        Assert.Equal(marked, Bundled.Find(word)!.Marked);

    [Fact]
    public void BundledDictionaryKnowsHomographs()
    {
        var found = Bundled.Find("замок")!;
        Assert.Equal(StressSource.Homograph, found.Source);
        Assert.Contains("з+амок", found.Alternatives.Append(found.Marked));
        Assert.Contains("зам+ок", found.Alternatives.Append(found.Marked));
    }

    [Theory]
    [InlineData("Потом поговорим.", "пот+ом поговор+им.")]           // seed fixes the homograph's default
    [InlineData("Я узнаю, все ли готово.", "+я узн+аю, вс+е ли гот+ово.")]  // ли is an enclitic
    [InlineData("Достопримечательности Москвы.", "достопримеч+ательности москв+ы.")]
    public void TheDefaultFrontEndUsesSeedThenDictionary(string text, string stressed) =>
        Assert.Equal(stressed, RussianFrontEnd.CreateDefault().Analyze(text).StressedText);

    [Fact]
    public void HomographsAreReported()
    {
        var analysis = RussianFrontEnd.CreateDefault().Analyze("Старый замок.");
        Assert.Contains(analysis.Warnings, w => w.StartsWith("Омограф: ") && w.Contains("+амок"));
    }

    [Fact]
    public void FewerWordsAreGuessedThanWithTheSeedAlone()
    {
        const string text = "Организация провела исследование и опубликовала подробные результаты экспериментов.";
        var seedOnly = new RussianFrontEnd(new RussianFrontEndOptions
        {
            Dictionaries = [StressLexicon.FromResource(RussianFrontEnd.SeedLexiconFile, StressSource.Dictionary)],
        });
        static int Guessed(RussianAnalysis a) => a.Warnings.Count(w => w.StartsWith("Ударение угадано"));
        Assert.True(Guessed(seedOnly.Analyze(text)) >= 5);
        Assert.Equal(0, Guessed(RussianFrontEnd.CreateDefault().Analyze(text)));
    }

    /// <summary>
    /// Every form in the dictionary, with its default reading, goes through the
    /// phonetic rules and the phoneme writer of both carriers. Slow (about a
    /// million words), so a sample by default; TIRUS_DICT_ALL=1 for all of them.
    /// </summary>
    [Fact]
    public void EveryDictionaryFormWritesValidPhonemes()
    {
        var all = Environment.GetEnvironmentVariable("TIRUS_DICT_ALL") == "1";
        ICarrierProfile[] carriers = [new EnglishCarrierProfile(), new SpanishCarrierProfile()];
        var checkedForms = 0;
        foreach (var (key, readings) in Bundled.Entries())
        {
            if (!all && checkedForms++ % 97 != 0) continue;
            var word = Bundled.Find(key)!;
            var phones = RussianG2P.Convert([word]);
            foreach (var carrier in carriers)
            {
                var phonemes = SoftVoicePhonemeWriter.WriteWord(phones, carrier);
                Assert.True(phonemes.Length > 0, key);
            }
            Assert.Equal(readings.Count, 1 + word.Alternatives.Count);
        }
    }
}

/// <summary>Noun homographs read from the words before them.</summary>
public class ContextualStressTests
{
    private static readonly RussianFrontEnd FrontEnd = RussianFrontEnd.CreateDefault();

    private static string Stressed(string text) => FrontEnd.Analyze(text).StressedText;

    [Theory]
    [InlineData("Он выпал из руки.", "рук+и")]        // preposition → genitive singular
    [InlineData("Мои руки замёрзли.", "р+уки")]       // plural modifier
    [InlineData("Он встал с левой ноги.", "ног+и")]   // preposition over a modifier
    [InlineData("Жители города.", "г+орода")]         // genitive attribute of a noun
    [InlineData("Большие города.", "город+а")]
    [InlineData("Нет места.", "м+еста")]              // quantity word
    [InlineData("Свободные места.", "мест+а")]
    [InlineData("Ни слова.", "сл+ова")]
    [InlineData("Эти слова.", "слов+а")]
    [InlineData("Высокие дома.", "дом+а")]
    [InlineData("Мы были дома.", "д+ома")]            // no cue: the default
    [InlineData("Талые воды.", "в+оды")]
    [InlineData("Стакан воды.", "вод+ы")]
    [InlineData("С другой стороны.", "сторон+ы")]
    public void ChoosesTheReadingTheContextExpects(string text, string marked) =>
        Assert.Contains(marked, Stressed(text).Split(' ', '.'));

    [Fact]
    public void AContextChoiceIsNotReportedAsAGuess()
    {
        var analysis = FrontEnd.Analyze("Он выпал из руки.");
        Assert.DoesNotContain(analysis.Warnings, w => w.Contains("руки") || w.Contains("рук+и"));
        Assert.Contains(analysis.Phrases.SelectMany(p => p.Words), w => w.StressSource == StressSource.Context);
    }

    [Fact]
    public void MarkupBeatsContext() =>
        Assert.Contains("р+уки", Stressed("Из р+уки.").Split(' ', '.'));

    [Fact]
    public void TheBundledHomographTableLoads()
    {
        var table = (HomographTable)RussianFrontEnd.FullHomographs.Source!;
        Assert.True(table.Count > 1000, $"{table.Count} homographs");
        var hands = table.Find("руки")!;
        Assert.Contains(hands, r => r.Reading.Stress == 1 && (r.Forms & NounInfoBits.NominativePlural) != 0);
        Assert.Contains(hands, r => r.Reading.Stress == 3 && (r.Forms & NounInfoBits.GenitiveSingular) != 0);
    }

    private static class NounInfoBits
    {
        public static readonly int NominativePlural = Grammar.NounInfo.Bit(Grammar.Case.Nominative, true);
        public static readonly int GenitiveSingular = Grammar.NounInfo.Bit(Grammar.Case.Genitive, false);
    }
}

/// <summary>The ending-based model for words no dictionary knows.</summary>
public class SuffixStressModelTests
{
    private static SuffixStressModel Model => (SuffixStressModel)RussianFrontEnd.FullPredictor.Model!;

    [Fact]
    public void TheBundledModelLoads() => Assert.True(Model.Count > 5000, $"{Model.Count} endings");

    [Theory]
    [InlineData("хайпанули", "хайпан+ули")]     // -нули: perfective -нуть, stressed suffix
    [InlineData("кринжанули", "кринжан+ули")]
    [InlineData("тиктоке", "тикт+оке")]
    [InlineData("блогершу", "блог+ершу")]
    [InlineData("гуглировать", "гугл+ировать")]  // -ировать
    [InlineData("мемология", "мемол+огия")]       // -ология
    public void GuessesUnknownWordsFromTheirEnding(string word, string marked) =>
        Assert.Equal(marked, RussianLetters.Mark(word, Model.Predict(word)));

    [Fact]
    public void TheFrontEndUsesTheModelAndStillWarns()
    {
        var analysis = RussianFrontEnd.CreateDefault().Analyze("Блогеры хайпанули в тиктоке.");
        Assert.Equal("бл+огеры хайпан+ули в тикт+оке.", analysis.StressedText);
        Assert.Contains("Ударение угадано: хайпан+ули", analysis.Warnings);
    }

    [Fact]
    public void TheModelRoundTrips()
    {
        using var stream = new MemoryStream();
        SuffixStressModel.Write(stream, [new(SuffixStressModel.Reverse("ать"), 2), new(SuffixStressModel.Reverse("о"), 1)]);
        stream.Position = 0;
        var model = SuffixStressModel.Load(stream, "test");
        Assert.Equal(2, model.VowelFromEnd("бежать")); // the ending "ать" → second vowel from the end
        Assert.Equal(1, model.VowelFromEnd("кино"));
        Assert.Equal(0, model.VowelFromEnd("дом"));
    }
}
