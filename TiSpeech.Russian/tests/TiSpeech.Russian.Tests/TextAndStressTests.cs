using TiSpeech.Russian;
using TiSpeech.Russian.Prosody;
using TiSpeech.Russian.Stress;
using TiSpeech.Russian.Text;
using Xunit;

namespace TiSpeech.Russian.Tests;

public class TokenizerTests
{
    [Fact]
    public void KeepsOffsetsAndLowerCases()
    {
        var tokens = Tokenizer.Tokenize("Привет, Мир!");
        Assert.Equal(
            [
                new Token(TokenKind.Word, "привет", 0, 6),
                new Token(TokenKind.Boundary, ",", 6, 1),
                new Token(TokenKind.Word, "мир", 8, 3),
                new Token(TokenKind.Boundary, "!", 11, 1),
            ],
            tokens);
    }

    [Fact]
    public void SplitsHyphenatedWordsIntoParts()
    {
        var tokens = Tokenizer.Tokenize("кто-то");
        Assert.Equal(new Token(TokenKind.Word, "кто", 0, 3), tokens[0]);
        Assert.Equal(new Token(TokenKind.Word, "то", 4, 2, AfterHyphen: true), tokens[1]);
    }

    [Theory]
    [InlineData("за́мок", "з+амок")]   // combining acute
    [InlineData("зам+ок", "зам+ок")]        // plus markup
    [InlineData("+Окно", "+окно")]           // plus before a capital
    [InlineData("ёж", "ёж")]           // е + combining diaeresis
    [InlineData("йод", "йод")]         // и + combining breve
    public void ReadsStressAndCombiningMarks(string text, string expected) =>
        Assert.Equal(expected, Assert.Single(Tokenizer.Tokenize(text)).Text);

    [Fact]
    public void DashBetweenSpacesIsAPhraseBoundary()
    {
        var kinds = Tokenizer.Tokenize("Москва - столица").Select(t => t.Kind);
        Assert.Equal([TokenKind.Word, TokenKind.Boundary, TokenKind.Word], kinds);
    }

    [Fact]
    public void SeparatesLatinAndNumbers()
    {
        var tokens = Tokenizer.Tokenize("OpenTalkIt 2024");
        Assert.Equal(TokenKind.Latin, tokens[0].Kind);
        Assert.Equal(new Token(TokenKind.Number, "2024", 11, 4), tokens[1]);
    }
}

public class NumberSpellerTests
{
    [Theory]
    [InlineData("0", "ноль")]
    [InlineData("7", "семь")]
    [InlineData("12", "двенадцать")]
    [InlineData("21", "двадцать один")]
    [InlineData("111", "сто одиннадцать")]
    [InlineData("1000", "тысяча")]
    [InlineData("1996", "тысяча девятьсот девяносто шесть")]
    [InlineData("2024", "две тысячи двадцать четыре")]
    [InlineData("5000", "пять тысяч")]
    [InlineData("21000", "двадцать одна тысяча")]
    [InlineData("11000", "одиннадцать тысяч")]
    [InlineData("2000000", "два миллиона")]
    [InlineData("1000000000", "миллиард")]
    [InlineData("007", "ноль ноль семь")]
    public void Spells(string digits, string words) => Assert.Equal(words, string.Join(' ', NumberSpeller.Spell(digits)));
}

public class StressTests
{
    private static readonly StressResolver Resolver = new([],
        [StressLexicon.FromResource(RussianFrontEnd.SeedLexiconFile, StressSource.Dictionary)]);

    [Theory]
    [InlineData("зам+ок", "зам+ок", StressSource.Markup)]
    [InlineData("ёлка", "+ёлка", StressSource.Yo)]
    [InlineData("еще", "ещ+ё", StressSource.Dictionary)]       // ё restored from the lexicon
    [InlineData("молоко", "молок+о", StressSource.Dictionary)]
    [InlineData("дом", "д+ом", StressSource.Monosyllable)]
    [InlineData("в", "в", StressSource.None)]
    [InlineData("организация", "организ+ация", StressSource.Predicted)]
    [InlineData("биология", "биол+огия", StressSource.Predicted)]
    public void Chain(string word, string marked, StressSource source)
    {
        var result = Resolver.Resolve(word, isClitic: false);
        Assert.Equal(marked, result.Marked);
        Assert.Equal(source, result.Source);
    }

    [Fact]
    public void MarkupBeatsClitic() =>
        Assert.Equal(StressSource.Markup, Resolver.Resolve("н+а", isClitic: true).Source);

    [Fact]
    public void UserLexiconBeatsDictionary()
    {
        var user = StressLexicon.Parse("молоко=м+олоко", "user", StressSource.UserLexicon);
        var resolver = new StressResolver([user],
            [StressLexicon.FromResource(RussianFrontEnd.SeedLexiconFile, StressSource.Dictionary)]);
        Assert.Equal("м+олоко", resolver.Resolve("молоко", false).Marked);
    }

    [Fact]
    public void LexiconRejectsUnmarkedPolysyllables() =>
        Assert.Throws<FormatException>(() => StressLexicon.Parse("молоко", "bad", StressSource.UserLexicon));

    [Fact]
    public void SeedLexiconLoadsAndHasNoDuplicatesThatDisagree()
    {
        var lexicon = StressLexicon.FromResource(RussianFrontEnd.SeedLexiconFile, StressSource.Dictionary);
        Assert.True(lexicon.Count > 300);
    }
}

public class PhraseTests
{
    [Theory]
    [InlineData("Как дела?", PhraseType.WhQuestion)]
    [InlineData("А где он?", PhraseType.WhQuestion)]
    [InlineData("Ты придёшь?", PhraseType.YesNoQuestion)]
    [InlineData("Знаешь ли ты, кто это?", PhraseType.YesNoQuestion)]
    [InlineData("Пришёл.", PhraseType.Statement)]
    [InlineData("Пришёл!", PhraseType.Statement)]
    [InlineData("Пришёл", PhraseType.Open)]
    public void ClassifiesTheLastPhrase(string text, PhraseType type) =>
        Assert.Equal(type, RussianFrontEnd.CreateDefault().Analyze(text).Phrases[^1].Type);
}
