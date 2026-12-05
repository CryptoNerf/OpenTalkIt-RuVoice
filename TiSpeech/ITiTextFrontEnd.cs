namespace TiSpeech;

/// <summary>
/// A text front end for a language the native engine has no module for.
///
/// It turns text into a SoftVoice phoneme string (the alphabet
/// <c>tispeech_text_to_phonemes</c> produces, e.g. <c>" /HEH5LOW WER5LD"</c>),
/// and the native engine then synthesises that string with the module of
/// <see cref="CarrierLanguage"/>. Everything below the phoneme string (voices,
/// personalities, pitch styles, voicing, events, export) is the original
/// engine's and works unchanged.
///
/// HONESTY CONTRACT: <see cref="NativeTiSpeechBackend"/> reports
/// <see cref="Language"/> as speakable only while the native engine can
/// synthesise <see cref="CarrierLanguage"/>.
/// </summary>
public interface ITiTextFrontEnd
{
    /// <summary>Short name, for messages and logs.</summary>
    string Name { get; }

    /// <summary>The language this front end reads, e.g. <see cref="TiLanguage.Russian"/>.</summary>
    TiLanguage Language { get; }

    /// <summary>The native language module that synthesises the phonemes.</summary>
    TiLanguage CarrierLanguage { get; }

    /// <summary>Description of the front end and its data, for the about box and tooltips.</summary>
    string? BuildInfo { get; }

    /// <summary>
    /// Convert <paramref name="text"/> to SoftVoice phonemes. Never throws for
    /// ordinary text: failures come back as a <see cref="TiPhonemeResult"/>.
    /// With <paramref name="wordMarks"/> each word is preceded by <c>@w</c> and
    /// its UTF-16 index in <paramref name="text"/>, which synthesis reports as
    /// <see cref="TiSpeechEventKind.Word"/>.
    /// </summary>
    TiPhonemeResult TextToPhonemes(string text, bool wordMarks);
}

/// <summary>
/// Routes text in a front-end language through its <see cref="ITiTextFrontEnd"/>
/// and the carrier's native synthesis; every other language goes to the inner
/// synthesizer unchanged, so English and Spanish audio stays the original's.
/// </summary>
internal sealed class FrontEndAwareSynthesizer : INativePcmSynthesizer
{
    private readonly INativePcmSynthesizer _inner;
    private readonly Dictionary<TiLanguage, ITiTextFrontEnd> _frontEnds = new();

    public FrontEndAwareSynthesizer(INativePcmSynthesizer inner, IEnumerable<ITiTextFrontEnd>? frontEnds)
    {
        _inner = inner;
        foreach (var frontEnd in frontEnds ?? [])
        {
            if (!IsNative(frontEnd.CarrierLanguage))
                throw new ArgumentException(
                    $"{frontEnd.Name}: the carrier must be a native language, not {frontEnd.CarrierLanguage}.",
                    nameof(frontEnds));
            if (IsNative(frontEnd.Language))
                throw new ArgumentException(
                    $"{frontEnd.Name}: {frontEnd.Language} already has a native front end.", nameof(frontEnds));
            if (!_frontEnds.TryAdd(frontEnd.Language, frontEnd))
                throw new ArgumentException(
                    $"Two front ends were given for {frontEnd.Language}.", nameof(frontEnds));
        }
    }

    private static bool IsNative(TiLanguage language) =>
        language is TiLanguage.English or TiLanguage.Spanish or TiLanguage.German;

    public IReadOnlyCollection<ITiTextFrontEnd> FrontEnds => _frontEnds.Values;

    public bool TryGet(TiLanguage language, out ITiTextFrontEnd frontEnd) =>
        _frontEnds.TryGetValue(language, out frontEnd!);

    /// <summary>Front-end languages whose phonemes can be written right now.</summary>
    public TiLanguageFlags FrontEndLanguages =>
        _frontEnds.Keys.Aggregate((TiLanguageFlags)0, (all, l) => all | (TiLanguageFlags)(uint)l);

    public TiEngineCapabilities Capabilities => _inner.Capabilities;
    public TiLanguageFlags Languages => _inner.Languages | FrontEndLanguages;

    /// <summary>A front-end language is speakable only while its carrier is.</summary>
    public TiLanguageFlags SynthesisLanguages
    {
        get
        {
            var native = _inner.SynthesisLanguages;
            var result = native;
            foreach (var (language, frontEnd) in _frontEnds)
                if ((native & (TiLanguageFlags)(uint)frontEnd.CarrierLanguage) != 0)
                    result |= (TiLanguageFlags)(uint)language;
            return result;
        }
    }

    public string? UnavailableReason => _inner.UnavailableReason;

    public TiSynthesisResult Render(TiLanguage language, string text, TiVoiceOptions options, TiUserDictionary? dictionary) =>
        Render(language, text, options, dictionary, TiSpeechEventMask.None);

    public TiSynthesisResult Render(TiLanguage language, string text, TiVoiceOptions options, TiUserDictionary? dictionary,
        TiSpeechEventMask events)
    {
        if (!_frontEnds.TryGetValue(language, out var frontEnd))
            return _inner.Render(language, text, options, dictionary, events);

        if ((_inner.SynthesisLanguages & (TiLanguageFlags)(uint)frontEnd.CarrierLanguage) == 0)
            return TiSynthesisResult.Failure(TiStatus.NoLanguage,
                $"{language} is spoken through the {frontEnd.CarrierLanguage} voice, " +
                $"which this build of the native engine cannot synthesise.");

        TiPhonemeResult phonemes;
        try
        {
            phonemes = frontEnd.TextToPhonemes(text, events.HasFlag(TiSpeechEventMask.Words));
        }
        catch (Exception ex)
        {
            return TiSynthesisResult.Failure(TiStatus.BadParam, $"{frontEnd.Name} failed: {ex.Message}");
        }
        if (!phonemes.IsSuccess)
            return TiSynthesisResult.Failure(phonemes.Status, phonemes.Message);
        if (string.IsNullOrWhiteSpace(phonemes.Phonemes))
            return TiSynthesisResult.Failure(TiStatus.BadParam, "Enter some text to speak.");
        return _inner.RenderPhonemes(frontEnd.CarrierLanguage, phonemes.Phonemes, options, events);
    }

    public TiSynthesisResult RenderPhonemes(TiLanguage language, string phonemes, TiVoiceOptions options,
        TiSpeechEventMask events) => _inner.RenderPhonemes(language, phonemes, options, events);
}
