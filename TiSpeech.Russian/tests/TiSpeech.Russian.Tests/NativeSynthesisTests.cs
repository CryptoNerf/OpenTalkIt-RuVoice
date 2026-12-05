using TiSpeech.Russian;
using TiSpeech.Russian.SoftVoice;
using Xunit;

namespace TiSpeech.Russian.Tests;

/// <summary>
/// End to end through the real native engine: Russian text, the front end's
/// phonemes, the carrier's synthesis. Skipped quietly when this machine has
/// no libtispeech built with the carrier, like OpenTalkIt.Tests' native tests.
/// </summary>
public class NativeSynthesisTests
{
    private static bool CanSynthesize(TiLanguage carrier) =>
        (TiSpeechNative.SynthesisLanguages & (TiLanguageFlags)(uint)carrier) != 0;

    /// <summary>
    /// The tests above pass quietly without the engine. CI sets
    /// TISPEECH_REQUIRE_NATIVE=1 so a missing or broken libtispeech fails the
    /// run instead of shipping a release that cannot speak.
    /// </summary>
    [Fact]
    public void TheEngineIsPresentWhenRequired()
    {
        if (Environment.GetEnvironmentVariable("TISPEECH_REQUIRE_NATIVE") != "1") return;
        Assert.True(TiSpeechNative.IsAvailable,
            $"libtispeech did not load: {TiSpeechNative.UnavailableReason} {TiSpeechNative.UnavailableDetail}");
        Assert.True(CanSynthesize(TiLanguage.English), "libtispeech has no English synthesis data, which Russian is spoken with.");
        Assert.True(CanSynthesize(TiLanguage.Spanish), "libtispeech has no Spanish synthesis data.");
    }

    public static TheoryData<string> Sentences =>
    [
        "Привет, как дела?",
        "Москва — столица России.",
        "Здравствуйте! Спасибо большое.",
        "Ты придёшь завтра?",
        "Съешь же ещё этих мягких французских булок, да выпей чаю.",
        "В 1996 году вышла программа Talk It.",
        "Щука, ёж, жена, цирк, счастье и солнце.",
    ];

    [Theory]
    [MemberData(nameof(Sentences))]
    public void SpanishCarrierSpeaksEverySentence(string text) => Speaks(new SpanishCarrierProfile(), text);

    [Theory]
    [MemberData(nameof(Sentences))]
    public void EnglishCarrierSpeaksEverySentence(string text) => Speaks(new EnglishCarrierProfile(), text);

    private static void Speaks(ICarrierProfile carrier, string text)
    {
        if (!CanSynthesize(carrier.Carrier)) return;
        var phonemes = RussianFrontEnd.CreateDefault(carrier).TextToPhonemes(text, wordMarks: true);
        Assert.True(phonemes.IsSuccess, phonemes.Message);
        var audio = TiSpeechNative.Synthesize(carrier.Carrier, phonemes.Phonemes, new TiVoiceOptions());
        Assert.True(audio.IsSuccess, $"{audio.Status}: {audio.Message} for \"{phonemes.Phonemes}\"");
        Assert.Equal(11025, audio.SampleRate);
        Assert.True(audio.Samples!.Length > 4096);
    }

    [Fact]
    public async Task BackendSpeaksRussianWithWordEventsAtTheWords()
    {
        if (!CanSynthesize(TiLanguage.English)) return;
        using var backend = new NativeTiSpeechBackend(new SilentPlayer(), [RussianFrontEnd.CreateDefault()]);
        Assert.True(backend.SynthesisLanguages.HasFlag(TiLanguageFlags.Russian));
        Assert.True(backend.Open(TiLanguageFlags.Russian));
        backend.SetLanguage(TiLanguage.Russian);
        backend.SetPersonality(TiPersonality.Female);

        const string text = "Привет, как дела?";
        var result = await backend.RenderAsync(text);

        Assert.True(result.IsSuccess, result.Message);
        var words = result.Events.Where(e => e.Kind == TiSpeechEventKind.Word).Select(e => e.Value).ToArray();
        Assert.Equal([0, 8, 12], words);
    }

    [Fact]
    public void PersonalitiesAndStylesApplyToRussian()
    {
        if (!CanSynthesize(TiLanguage.English)) return;
        var phonemes = RussianFrontEnd.CreateDefault().TextToPhonemes("Доброе утро.", false).Phonemes;
        var male = TiSpeechNative.Synthesize(TiLanguage.English, phonemes, new TiVoiceOptions(TiPersonality.Male));
        var robot = TiSpeechNative.Synthesize(TiLanguage.English, phonemes,
            new TiVoiceOptions(TiPersonality.Robotoid, F0Style: (int)TiF0Style.Monotone));
        var whisper = TiSpeechNative.Synthesize(TiLanguage.English, phonemes,
            new TiVoiceOptions(TiPersonality.Female, Voicing: (int)TiVoicingMode.Whispered));
        Assert.True(male.IsSuccess && robot.IsSuccess && whisper.IsSuccess);
        Assert.NotEqual(male.Samples, robot.Samples);
        Assert.NotEqual(male.Samples, whisper.Samples);
    }

    [Fact]
    public void LongTextSynthesisesInOneCall()
    {
        if (!CanSynthesize(TiLanguage.English)) return;
        var paragraph = string.Join(' ', Enumerable.Repeat(
            "Сегодня хорошая погода, и мы пойдём гулять в парк. Потом мы будем читать книги дома.", 25));
        var phonemes = RussianFrontEnd.CreateDefault().TextToPhonemes(paragraph, wordMarks: true);
        Assert.True(phonemes.IsSuccess, phonemes.Message);
        var audio = TiSpeechNative.Synthesize(TiLanguage.English, phonemes.Phonemes, new TiVoiceOptions(),
            TiSpeechEventMask.Words);
        Assert.True(audio.IsSuccess, $"{audio.Status}: {audio.Message}");
        // A few seconds a sentence: a truncated render would be far shorter.
        Assert.True(audio.Samples!.Length > 50 * 11025, $"only {audio.Samples.Length} samples");
        Assert.Equal(paragraph.LastIndexOf("дома", StringComparison.Ordinal),
            audio.Events.Where(e => e.Kind == TiSpeechEventKind.Word).Max(e => e.Value));
    }

    /// <summary>
    /// TalkIt_OSS crashes with SIGSEGV on " LX." and " AA5 RX.": a word made of a
    /// syllabic liquid alone before punctuation. The front end must never write one.
    /// </summary>
    [Theory]
    [InlineData("Л.")]
    [InlineData("стол л.")]
    [InlineData("Ну л, р.")]
    public void NeverWritesALoneSyllabicLiquid(string text)
    {
        foreach (var carrier in Carriers)
        {
            var phonemes = RussianFrontEnd.CreateDefault(carrier).TextToPhonemes(text, wordMarks: false).Phonemes;
            Assert.DoesNotMatch(@"(^| )(LX|RX)[.,?]?( |$)", phonemes);
            if (CanSynthesize(carrier.Carrier))
                Assert.True(TiSpeechNative.Synthesize(carrier.Carrier, phonemes, new TiVoiceOptions()).IsSuccess);
        }
    }

    private static ICarrierProfile[] Carriers => [new EnglishCarrierProfile(), new SpanishCarrierProfile()];

    [Fact]
    public void InventoryMatchesTheEnginesParser()
    {
        // The name parser is shared by both modules (TIBASE32).
        if (!CanSynthesize(TiLanguage.Spanish)) return;
        var letters = SoftVoiceInventory.OneCharacterNames.Where(char.IsAsciiLetterUpper).Select(c => c.ToString());
        var phonemes = SoftVoiceInventory.TwoCharacterNames.Where(n => n is not ("@w" or "/C")).Concat(letters);
        foreach (var name in phonemes)
        {
            var audio = TiSpeechNative.Synthesize(TiLanguage.Spanish, $" AA5{name}AA", new TiVoiceOptions());
            Assert.True(audio.IsSuccess, $"{name}: {audio.Status}");
        }
        // In the phoneme tables, but not a name: the parser reads "YU" as Y + an invalid "U".
        Assert.False(TiSpeechNative.Synthesize(TiLanguage.Spanish, " AA5YUAA", new TiVoiceOptions()).IsSuccess);
    }

    [Theory]
    [InlineData(TiLanguage.English)]
    [InlineData(TiLanguage.Spanish)]
    public void RandomRussianTextAlwaysSynthesises(TiLanguage carrierLanguage)
    {
        if (!CanSynthesize(carrierLanguage)) return;
        var random = new Random(12345);
        const string letters = "абвгдеёжзийклмнопрстуфхцчшщъыьэюя";
        var frontEnd = RussianFrontEnd.CreateDefault(Carriers.Single(c => c.Carrier == carrierLanguage));
        // TIRUS_FUZZ_ROUNDS=20000 for a long run; a native crash kills the test host.
        var rounds = int.TryParse(Environment.GetEnvironmentVariable("TIRUS_FUZZ_ROUNDS"), out var n) ? n : 200;
        for (var round = 0; round < rounds; round++)
        {
            var words = Enumerable.Range(0, random.Next(1, 8)).Select(_ =>
                new string(Enumerable.Range(0, random.Next(1, 10)).Select(_ => letters[random.Next(letters.Length)]).ToArray()));
            var text = string.Join(' ', words) + random.Next(4) switch { 0 => ".", 1 => "?", 2 => ",", _ => "" };
            var phonemes = frontEnd.TextToPhonemes(text, wordMarks: true);
            Assert.True(phonemes.IsSuccess, $"{text}: {phonemes.Message}");
            if (string.IsNullOrWhiteSpace(phonemes.Phonemes)) continue;
            var audio = TiSpeechNative.Synthesize(carrierLanguage, phonemes.Phonemes, new TiVoiceOptions());
            Assert.True(audio.IsSuccess, $"{text} → \"{phonemes.Phonemes}\": {audio.Status} {audio.Message}");
        }
    }

    /// <summary>Real words in random order: every phoneme pattern the dictionary produces reaches the engine.</summary>
    [Theory]
    [InlineData(TiLanguage.English)]
    [InlineData(TiLanguage.Spanish)]
    public void RandomDictionaryWordsSynthesise(TiLanguage carrierLanguage)
    {
        if (!CanSynthesize(carrierLanguage)) return;
        var dictionary = (TiSpeech.Russian.Stress.CompactStressDictionary)RussianFrontEnd.FullDictionary.Source!;
        var keys = dictionary.Entries().Select(e => e.Key).Where((_, i) => i % 211 == 0).ToArray();
        var random = new Random(4242);
        var frontEnd = RussianFrontEnd.CreateDefault(Carriers.Single(c => c.Carrier == carrierLanguage));
        // TIRUS_FUZZ_ROUNDS=20000 for a long run; a native crash kills the test host.
        var rounds = int.TryParse(Environment.GetEnvironmentVariable("TIRUS_FUZZ_ROUNDS"), out var n) ? n : 100;
        for (var round = 0; round < rounds; round++)
        {
            var text = string.Join(' ', Enumerable.Range(0, random.Next(1, 9)).Select(_ => keys[random.Next(keys.Length)]))
                       + random.Next(4) switch { 0 => ".", 1 => "?", 2 => ",", _ => "" };
            var phonemes = frontEnd.TextToPhonemes(text, wordMarks: true);
            Assert.True(phonemes.IsSuccess, $"{text}: {phonemes.Message}");
            var audio = TiSpeechNative.Synthesize(carrierLanguage, phonemes.Phonemes, new TiVoiceOptions());
            Assert.True(audio.IsSuccess, $"{text} → \"{phonemes.Phonemes}\": {audio.Status} {audio.Message}");
        }
    }

    private sealed class SilentPlayer : IPcmPlayer
    {
        public string? UnavailableReason => null;
        public Task PlayAsync(byte[] samples, int sampleRate, Action started, CancellationToken cancellationToken)
        {
            started();
            return Task.CompletedTask;
        }
        public void Pause() { }
        public void Resume() { }
        public void Dispose() { }
    }
}
