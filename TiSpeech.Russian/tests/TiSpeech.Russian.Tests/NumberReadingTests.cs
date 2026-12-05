using TiSpeech.Russian.Grammar;
using Xunit;

namespace TiSpeech.Russian.Tests;

public class NumeralTests
{
    [Theory]
    [InlineData(1, Case.Nominative, Gender.Feminine, false, "одна")]
    [InlineData(1, Case.Accusative, Gender.Feminine, false, "одну")]
    [InlineData(1, Case.Accusative, Gender.Masculine, true, "одного")]
    [InlineData(2, Case.Nominative, Gender.Feminine, false, "две")]
    [InlineData(2, Case.Accusative, Gender.Masculine, true, "двух")]
    [InlineData(22, Case.Accusative, Gender.Masculine, true, "двадцать два")] // compound: no animate genitive
    [InlineData(5, Case.Instrumental, Gender.Masculine, false, "пятью")]
    [InlineData(8, Case.Genitive, Gender.Masculine, false, "восьми")]
    [InlineData(8, Case.Instrumental, Gender.Masculine, false, "восемью")]
    [InlineData(40, Case.Dative, Gender.Masculine, false, "сорока")]
    [InlineData(90, Case.Instrumental, Gender.Masculine, false, "девяноста")]
    [InlineData(254, Case.Instrumental, Gender.Masculine, false, "двумястами пятьюдесятью четырьмя")]
    [InlineData(1000, Case.Nominative, Gender.Masculine, false, "тысяча")]
    [InlineData(1000, Case.Accusative, Gender.Masculine, false, "тысячу")]
    [InlineData(1000, Case.Dative, Gender.Masculine, false, "тысяче")]
    [InlineData(2000, Case.Nominative, Gender.Masculine, false, "две тысячи")]
    [InlineData(5000, Case.Prepositional, Gender.Masculine, false, "пяти тысячах")]
    [InlineData(21000, Case.Accusative, Gender.Masculine, false, "двадцать одну тысячу")]
    [InlineData(1500, Case.Prepositional, Gender.Masculine, false, "тысяче пятистах")]
    [InlineData(3_000_000, Case.Genitive, Gender.Masculine, false, "трёх миллионов")]
    [InlineData(-5, Case.Nominative, Gender.Masculine, false, "минус пять")]
    [InlineData(0, Case.Genitive, Gender.Masculine, false, "ноля")]
    public void Cardinals(long n, Case @case, Gender gender, bool animate, string words) =>
        Assert.Equal(words, string.Join(' ', Numerals.Cardinal(n, @case, gender, animate)));

    [Theory]
    [InlineData(1, Case.Nominative, Gender.Masculine, "первый")]
    [InlineData(2, Case.Nominative, Gender.Masculine, "второй")]
    [InlineData(3, Case.Prepositional, Gender.Masculine, "третьем")]
    [InlineData(3, Case.Nominative, Gender.Feminine, "третья")]
    [InlineData(5, Case.Prepositional, Gender.Feminine, "пятой")]
    [InlineData(40, Case.Nominative, Gender.Masculine, "сороковой")]
    [InlineData(100, Case.Genitive, Gender.Masculine, "сотого")]
    [InlineData(1996, Case.Prepositional, Gender.Masculine, "тысяча девятьсот девяносто шестом")]
    [InlineData(2000, Case.Prepositional, Gender.Masculine, "двухтысячном")]
    [InlineData(2024, Case.Genitive, Gender.Masculine, "две тысячи двадцать четвёртого")]
    [InlineData(1900, Case.Nominative, Gender.Masculine, "тысяча девятисотый")]
    [InlineData(300_000, Case.Nominative, Gender.Masculine, "трёхсоттысячный")]
    [InlineData(1_000_000, Case.Nominative, Gender.Masculine, "миллионный")]
    public void Ordinals(long n, Case @case, Gender gender, string words) =>
        Assert.Equal(words, string.Join(' ', Numerals.Ordinal(n, @case, gender)));

    [Fact]
    public void PluralOrdinals() =>
        Assert.Equal("девяностых", string.Join(' ', Numerals.Ordinal(90, Case.Prepositional, gender: null)));

    [Theory]
    [InlineData(1, Plurality.One)]
    [InlineData(21, Plurality.One)]
    [InlineData(11, Plurality.Many)]
    [InlineData(3, Plurality.Few)]
    [InlineData(13, Plurality.Many)]
    [InlineData(104, Plurality.Few)]
    [InlineData(5, Plurality.Many)]
    public void PluralityFollowsTheLastDigits(long n, Plurality plurality) => Assert.Equal(plurality, Numerals.PluralityOf(n));
}

/// <summary>Numbers read in context through the default front end and the bundled noun lexicon.</summary>
public class NumberReadingTests
{
    private static readonly RussianFrontEnd FrontEnd = RussianFrontEnd.CreateDefault();

    private static string Read(string text) => string.Join(' ', FrontEnd.Analyze(text).Phrases
        .SelectMany(p => p.Words).Select(w => w.Spelling.Replace("+", "")));

    [Theory]
    // Gender and number agreement.
    [InlineData("2 книги", "две книги")]
    [InlineData("21 тетрадь", "двадцать одна тетрадь")]
    [InlineData("1 грушу", "одну грушу")]
    [InlineData("5 яблок", "пять яблок")]
    [InlineData("22 семьи", "двадцать две семьи")]
    [InlineData("2 рубля", "два рубля")]
    // Case from the noun.
    [InlineData("вижу 2 студентов", "вижу двух студентов")]
    [InlineData("дал 5 студентам", "дал пяти студентам")]
    [InlineData("с 3 друзьями", "с тремя друзьями")]
    [InlineData("о 3 книгах", "о трёх книгах")]
    [InlineData("в 5 домах", "в пяти домах")]
    [InlineData("около 100 человек", "около ста человек")]
    [InlineData("по 1 яблоку", "по одному яблоку")]
    [InlineData("по 2 груши", "по две груши")]
    // Case from the preposition when there is no noun.
    [InlineData("до 7", "до семи")]
    [InlineData("в 5", "в пять")]
    // Ordinals.
    [InlineData("в 1996 году", "в тысяча девятьсот девяносто шестом году")]
    [InlineData("в 2000 году", "в двухтысячном году")]
    [InlineData("с 2010 по 2020 год", "с две тысячи десятого по две тысячи двадцатый год")]
    [InlineData("в 5-й квартире", "в пятой квартире")]
    [InlineData("на 1-м этаже", "на первом этаже")]
    [InlineData("1-го сентября", "первого сентября")]
    [InlineData("в 90-х годах", "в девяностых годах")]
    [InlineData("на 3 этаже", "на третьем этаже")]
    [InlineData("в 21 веке", "в двадцать первом веке")]
    [InlineData("в 1 классе", "в первом классе")]
    [InlineData("до 5-ти лет", "до пяти лет")]
    // Dates and time.
    [InlineData("Сегодня 5 мая.", "сегодня пятое мая")]
    [InlineData("Я родился 12 апреля 1985 года.", "я родился двенадцатого апреля тысяча девятьсот восемьдесят пятого года")]
    [InlineData("Встреча 05.12.2026.", "встреча пятого декабря две тысячи двадцать шестого года")]
    [InlineData("в 10:30", "в десять тридцать")]
    [InlineData("в 9:05", "в девять ноль пять")]
    // Forms of writing numbers.
    [InlineData("10 000 человек", "десять тысяч человек")]
    [InlineData("1 000 000 зрителей", "миллион зрителей")]
    [InlineData("ставка 3,5%", "ставка три целых пять десятых процента")]
    [InlineData("на 15%", "на пятнадцать процентов")]
    [InlineData("1%", "один процент")]
    [InlineData("бюджет $500", "бюджет пятьсот долларов")]
    [InlineData("температура -5 градусов", "температура минус пять градусов")]
    [InlineData("код 007", "код ноль ноль семь")]
    public void ReadsNumbersInContext(string text, string spoken) => Assert.Equal(spoken, Read(text));

    [Fact]
    public void NumberWordsAreMarkedAtTheNumber()
    {
        var words = FrontEnd.Analyze("в 1996 году").Phrases.Single().Words;
        Assert.All(words.Skip(1).Take(4), w => Assert.Equal((2, 4), (w.Start, w.Length)));
    }

    [Fact]
    public void WithoutTheNounLexiconNumbersStillRead()
    {
        var frontEnd = new RussianFrontEnd(new RussianFrontEndOptions());
        Assert.Equal("два книги", string.Join(' ', frontEnd.Analyze("2 книги").Phrases.Single().Words.Select(w => w.Spelling.Replace("+", ""))));
    }

    [Fact]
    public void TheBundledNounLexiconLoads()
    {
        var nouns = (NounLexicon)RussianFrontEnd.FullNouns.Lexicon!;
        Assert.True(nouns.Count > 200_000, $"{nouns.Count} forms");
        var book = nouns.Find("книги")!.Value;
        Assert.True(book.Has(Case.Genitive, plural: false) && book.Has(Case.Nominative, plural: true));
        Assert.Equal(Gender.Feminine, book.Gender);
        Assert.True(nouns.Find("студентов")!.Value.IsAnimate);
        Assert.Null(nouns.Find("красивый"));
    }

    /// <summary>Any mix of digits, separators, signs and words reads without throwing.</summary>
    [Fact]
    public void RandomNumberTextAlwaysReads()
    {
        string[] pieces =
        [
            "0", "1", "2", "5", "11", "21", "007", "1996", "2024", "10", "000", "999999999999", "1234567890123",
            " ", " ", ".", ",", ":", "-", "–", "−", "%", "$", "€", "₽", "№", "й", "го", "х", "ти", "е",
            " в ", " с ", " по ", " до ", " года", " году", " мая", " книги", " студентов", " веке", " этаже", " рублей",
        ];
        var random = new Random(777);
        var rounds = int.TryParse(Environment.GetEnvironmentVariable("TIRUS_FUZZ_ROUNDS"), out var n) ? n : 2000;
        for (var round = 0; round < rounds; round++)
        {
            var text = string.Concat(Enumerable.Range(0, random.Next(1, 12)).Select(_ => pieces[random.Next(pieces.Length)]));
            var result = FrontEnd.TextToPhonemes(text, wordMarks: true);
            Assert.True(result.IsSuccess, $"\"{text}\": {result.Message}");
        }
    }

    [Fact]
    public void NounLexiconRoundTrips()
    {
        using var stream = new MemoryStream();
        NounLexicon.Write(stream, [new("стол", new NounInfo((ushort)NounInfo.Bit(Case.Nominative, false), NounFlags.Masculine | NounFlags.Inanimate))]);
        stream.Position = 0;
        var table = NounLexicon.Load(stream, "test");
        Assert.Equal(Gender.Masculine, table.Find("стол")!.Value.Gender);
        Assert.Null(table.Find("стул"));
    }
}
