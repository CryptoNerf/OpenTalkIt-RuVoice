using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;
using OpenTalkIt.ViewModels;
using TiSpeech;
using TiSpeech.Russian;
using Xunit;

namespace OpenTalkIt.Tests;

/// <summary>
/// The ITiTextFrontEnd seam in NativeTiSpeechBackend: a front-end language is
/// routed through its front end and spoken with the carrier's native
/// synthesis; native languages are untouched; and the backend never claims a
/// front-end language whose carrier it cannot synthesise.
/// </summary>
public class FrontEndRoutingTests
{
    private sealed class Synth(TiLanguageFlags synthesis) : INativePcmSynthesizer
    {
        public readonly List<(TiLanguage Language, string Input, bool Phonemes, TiSpeechEventMask Events)> Calls = [];
        public TiEngineCapabilities Capabilities => TiEngineCapabilities.Synthesis | TiEngineCapabilities.TextToPhonemes;
        public TiLanguageFlags Languages => TiLanguageFlags.English | TiLanguageFlags.Spanish;
        public TiLanguageFlags SynthesisLanguages => synthesis;
        public string? UnavailableReason => null;

        public TiSynthesisResult Render(TiLanguage language, string text, TiVoiceOptions options, TiUserDictionary? dictionary)
            => Render(language, text, options, dictionary, TiSpeechEventMask.None);

        public TiSynthesisResult Render(TiLanguage language, string text, TiVoiceOptions options, TiUserDictionary? dictionary,
            TiSpeechEventMask events)
        {
            Calls.Add((language, text, false, events));
            return new(TiStatus.Ok, [1], 11025);
        }

        public TiSynthesisResult RenderPhonemes(TiLanguage language, string phonemes, TiVoiceOptions options,
            TiSpeechEventMask events)
        {
            Calls.Add((language, phonemes, true, events));
            return new(TiStatus.Ok, [2], 11025);
        }
    }

    private sealed class FrontEnd(TiLanguage language = TiLanguage.Russian, TiLanguage carrier = TiLanguage.Spanish)
        : ITiTextFrontEnd
    {
        public string Name => "test front end";
        public TiLanguage Language => language;
        public TiLanguage CarrierLanguage => carrier;
        public string? BuildInfo => "test front end info";
        public bool LastWordMarks;
        public Func<string, TiPhonemeResult> Convert { get; init; } = text => TiPhonemeResult.Success(" PH5 " + text.Length);

        public TiPhonemeResult TextToPhonemes(string text, bool wordMarks)
        {
            LastWordMarks = wordMarks;
            return Convert(text);
        }
    }

    private sealed class Player : IPcmPlayer
    {
        public string? UnavailableReason => null;
        public Task PlayAsync(byte[] samples, int sampleRate, Action started, CancellationToken token)
        {
            started();
            return Task.CompletedTask;
        }
        public void Pause() { }
        public void Resume() { }
        public void Dispose() { }
    }

    [Fact]
    public async Task FrontEndLanguageIsSpokenThroughTheCarrier()
    {
        var synth = new Synth(TiLanguageFlags.English | TiLanguageFlags.Spanish);
        var frontEnd = new FrontEnd();
        using var backend = new NativeTiSpeechBackend(new Player(), synth, [frontEnd]);
        backend.SetLanguage(TiLanguage.Russian);

        var result = await backend.RenderAsync("привет");

        Assert.True(result.IsSuccess);
        var call = Assert.Single(synth.Calls);
        Assert.Equal((TiLanguage.Spanish, " PH5 6", true), (call.Language, call.Input, call.Phonemes));
        // Word events are on by default, so the front end must write word marks.
        Assert.True(frontEnd.LastWordMarks);
    }

    [Fact]
    public async Task NativeLanguagesAreUntouched()
    {
        var synth = new Synth(TiLanguageFlags.English | TiLanguageFlags.Spanish);
        using var backend = new NativeTiSpeechBackend(new Player(), synth, [new FrontEnd()]);
        backend.SetLanguage(TiLanguage.English);

        await backend.RenderAsync("hello");

        Assert.Equal((TiLanguage.English, "hello", false), (synth.Calls[0].Language, synth.Calls[0].Input, synth.Calls[0].Phonemes));
    }

    [Fact]
    public void FrontEndLanguageNeedsItsCarrier()
    {
        // English only: the Spanish carrier is missing, so Russian is not speakable.
        var backend = new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.English), [new FrontEnd()]);
        Assert.False(backend.SynthesisLanguages.HasFlag(TiLanguageFlags.Russian));
        Assert.True(backend.SupportedLanguages.HasFlag(TiLanguageFlags.Russian)); // phoneme preview still works
        string? error = null;
        backend.Error += (_, message) => error = message;
        Assert.False(backend.Open(TiLanguageFlags.Russian));
        Assert.NotNull(error);
        backend.Dispose();
    }

    [Fact]
    public async Task MissingCarrierFailsRenderingHonestly()
    {
        using var backend = new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.English), [new FrontEnd()]);
        backend.SetLanguage(TiLanguage.Russian);
        var result = await backend.RenderAsync("привет");
        Assert.False(result.IsSuccess);
        Assert.Equal(TiStatus.NoLanguage, result.Status);
        Assert.Null(result.Samples);
    }

    [Fact]
    public async Task FrontEndFailureIsReportedNotSpoken()
    {
        var frontEnd = new FrontEnd { Convert = _ => TiPhonemeResult.Failure(TiStatus.BadParam, "no") };
        var synth = new Synth(TiLanguageFlags.Spanish);
        using var backend = new NativeTiSpeechBackend(new Player(), synth, [frontEnd]);
        backend.SetLanguage(TiLanguage.Russian);
        var result = await backend.RenderAsync("x");
        Assert.False(result.IsSuccess);
        Assert.Empty(synth.Calls);
    }

    [Fact]
    public void PhonemePreviewUsesTheFrontEnd()
    {
        using var backend = new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.Spanish), [new FrontEnd()]);
        var result = backend.TextToPhonemes(TiLanguage.Russian, "дом");
        Assert.Equal(" PH5 3", result.Phonemes);
    }

    [Theory]
    [InlineData(TiLanguage.Russian, TiLanguage.Russian)] // carrier must be native
    [InlineData(TiLanguage.Spanish, TiLanguage.English)] // a native language has its own front end
    public void RejectsMisconfiguredFrontEnds(TiLanguage language, TiLanguage carrier) =>
        Assert.Throws<ArgumentException>(() =>
            new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.Spanish), [new FrontEnd(language, carrier)]));

    [Fact]
    public void DescribesRussian() =>
        Assert.Equal("English, Russian", TiSpeechNative.DescribeLanguages(TiLanguageFlags.English | TiLanguageFlags.Russian));

    [Fact]
    public void RealRussianFrontEndPlugsIn()
    {
        using var backend = new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.English),
            [RussianFrontEnd.CreateDefault()]);
        Assert.True(backend.SynthesisLanguages.HasFlag(TiLanguageFlags.Russian));
        Assert.Equal(" PRIHVEH5T.", backend.TextToPhonemes(TiLanguage.Russian, "Привет.").Phonemes);
    }

    [Fact]
    public void PhonemeViewModelAcceptsRussian()
    {
        using var backend = new NativeTiSpeechBackend(new Player(), new Synth(TiLanguageFlags.English),
            [RussianFrontEnd.CreateDefault()]);
        var vm = new PhonemeControlViewModel(backend, () => "Москва", () => TiLanguage.Russian);
        vm.ShowPhonemesCommand.Execute(null);
        Assert.Equal(" MAHSKVAA5", vm.Phonemes);
        Assert.Contains("Russian", vm.SupportedLanguages);
    }
}
