using System.Text;
using TiSpeech.Russian.Grammar;
using TiSpeech.Russian.Phonetics;
using TiSpeech.Russian.Prosody;
using TiSpeech.Russian.SoftVoice;
using TiSpeech.Russian.Stress;
using TiSpeech.Russian.Text;

namespace TiSpeech.Russian;

public sealed record RussianFrontEndOptions
{
    /// <summary>The native module that voices the phonemes, and how phones map to its names.</summary>
    public ICarrierProfile Carrier { get; init; } = new EnglishCarrierProfile();

    /// <summary>The user's own word lists; consulted right after stress marks in the text.</summary>
    public IReadOnlyList<IStressSource> UserLexicons { get; init; } = [];

    /// <summary>Form dictionaries, consulted after ё.</summary>
    public IReadOnlyList<IStressSource> Dictionaries { get; init; } = [];

    /// <summary>Noun forms with case and gender, for reading numbers in agreement; null reads them in the nominative.</summary>
    public INounLexicon? Nouns { get; init; }

    /// <summary>Guesses stress for words no dictionary knows; null uses the hand-written rules.</summary>
    public IStressPredictor? Predictor { get; init; }

    /// <summary>Noun homographs with the form of each reading, for choosing a reading from context.</summary>
    public IHomographSource? Homographs { get; init; }

    /// <summary>English SoftVoice phonemes for a Latin word, or null when unavailable.</summary>
    public Func<string, string?>? LatinPhonemizer { get; init; }
}

/// <summary>One word of the analysis: where it is in the text, its stress, phones and phonemes.</summary>
/// <param name="Spelling">Lower case with '+' before the stressed vowel, or the Latin word as written.</param>
/// <param name="StressSource">Where the stress came from; null for Latin words.</param>
public sealed record AnalyzedWord(int Start, int Length, string Spelling, StressSource? StressSource,
    IReadOnlyList<PhoneToken> Phones, string Phonemes)
{
    public string Ipa => RuPhones.ToIpa(Phones);
}

public sealed record AnalyzedPhrase(IReadOnlyList<AnalyzedWord> Words, PhraseType Type);

/// <summary>Everything the front end decided about a text, for the analysis view and tests.</summary>
public sealed record RussianAnalysis(IReadOnlyList<AnalyzedPhrase> Phrases, IReadOnlyList<string> Warnings)
{
    /// <summary>The text as read: "прив+ет, как дел+а".</summary>
    public string StressedText => string.Join(" ", Phrases.Select(p =>
        string.Join(" ", p.Words.Select(w => w.Spelling)) + PhraseClassifier.SoftVoiceMark(p.Type)));

    public string Ipa => string.Join(" | ", Phrases.Select(p => string.Join(" ", p.Words.Select(w => w.Ipa))));

    /// <summary>The SoftVoice phoneme string, optionally with "@w" word marks.</summary>
    public string ToPhonemes(bool wordMarks)
    {
        var text = new StringBuilder();
        foreach (var phrase in Phrases)
        {
            var written = 0;
            foreach (var word in phrase.Words)
            {
                if (word.Phonemes.Length == 0) continue;
                text.Append(' ');
                if (wordMarks) text.Append("@w").Append(word.Start).Append(' ');
                text.Append(word.Phonemes);
                written++;
            }
            if (written > 0) text.Append(PhraseClassifier.SoftVoiceMark(phrase.Type));
        }
        return text.ToString();
    }
}

/// <summary>
/// Russian text to SoftVoice phonemes (docs/RUSSIAN_TTS_ARCHITECTURE.md in
/// OpenTalkIt): tokens and numbers, stress, phonetic words with clitics,
/// grapheme-to-phone rules, phrase intonation, and the carrier's phonemes.
/// Thread-safe: it holds no per-call state.
/// </summary>
public sealed class RussianFrontEnd : ITiTextFrontEnd
{
    public const string SeedLexiconFile = "ru_stress_seed.txt";

    private readonly RussianFrontEndOptions _options;
    private readonly StressResolver _stress;

    public RussianFrontEnd(RussianFrontEndOptions options)
    {
        _options = options;
        _stress = new StressResolver(options.UserLexicons, options.Dictionaries, options.Predictor);
    }

    /// <summary>
    /// The full form dictionary bundled with this assembly, shared by every
    /// front end in the process and loaded on first use (or by <see cref="Preload"/>).
    /// </summary>
    public static LazyStressSource FullDictionary { get; } =
        new(CompactStressDictionary.ResourceFile, CompactStressDictionary.FromResource);

    /// <summary>The noun lexicon bundled with this assembly, shared and loaded on first use.</summary>
    public static LazyNounLexicon FullNouns { get; } = new(NounLexicon.ResourceFile, NounLexicon.FromResource);

    /// <summary>The ending-based stress model bundled with this assembly, shared and loaded on first use.</summary>
    public static LazyStressPredictor FullPredictor { get; } = new(SuffixStressModel.ResourceFile, SuffixStressModel.FromResource);

    /// <summary>The noun homograph table bundled with this assembly, shared and loaded on first use.</summary>
    public static LazyHomographSource FullHomographs { get; } = new(HomographTable.ResourceFile, HomographTable.FromResource);

    /// <summary>
    /// The configuration the app uses: the English carrier (chosen by ear
    /// over Spanish in phase 0); the curated seed lexicon, which also fixes
    /// the default of frequent homographs, ahead of the full dictionary; and
    /// Latin words through the native English front end when this build has it.
    /// </summary>
    public static RussianFrontEnd CreateDefault(ICarrierProfile? carrier = null, IStressSource? userLexicon = null) =>
        new(new RussianFrontEndOptions
        {
            Carrier = carrier ?? new EnglishCarrierProfile(),
            UserLexicons = userLexicon is null ? [] : [userLexicon],
            Dictionaries = [StressLexicon.FromResource(SeedLexiconFile, StressSource.Dictionary), FullDictionary],
            Nouns = FullNouns,
            Homographs = FullHomographs,
            Predictor = FullPredictor,
            LatinPhonemizer = NativeEnglishPhonemes,
        });

    /// <summary>Loads lazily loaded dictionaries on a worker thread, so the first Russian text is not delayed.</summary>
    public Task Preload() => Task.WhenAll(_options.Dictionaries.Concat(_options.UserLexicons)
        .OfType<LazyStressSource>().Select(d => d.Preload())
        .Concat(_options.Nouns is LazyNounLexicon nouns ? [nouns.Preload()] : [])
        .Concat(_options.Homographs is LazyHomographSource homographs ? [homographs.Preload()] : [])
        .Concat(_options.Predictor is LazyStressPredictor predictor ? [predictor.Preload()] : []));

    private static string? NativeEnglishPhonemes(string word)
    {
        if (!TiSpeechNative.SupportsLanguage(TiLanguage.English)) return null;
        var result = TiSpeechNative.TextToPhonemes(TiLanguage.English, word);
        return result.IsSuccess ? result.Phonemes : null;
    }

    public string Name => "Russian front end";
    public TiLanguage Language => TiLanguage.Russian;
    public TiLanguage CarrierLanguage => _options.Carrier.Carrier;
    public ICarrierProfile Carrier => _options.Carrier;

    public string? BuildInfo =>
        $"Russian: managed front end, {_options.Carrier.Name} carrier, " +
        string.Join(", ", _options.Dictionaries.Select(d => d switch
        {
            StressLexicon lexicon => $"{d.Name} {lexicon.Count} forms",
            LazyStressSource { IsLoaded: false } => $"{d.Name} not loaded yet",
            LazyStressSource { Source: CompactStressDictionary full } => $"{d.Name} {full.Count} forms",
            LazyStressSource lazy => $"{d.Name} unavailable ({lazy.LoadError})",
            _ => d.Name,
        }));

    public TiPhonemeResult TextToPhonemes(string text, bool wordMarks)
    {
        ArgumentNullException.ThrowIfNull(text);
        try
        {
            return TiPhonemeResult.Success(Analyze(text).ToPhonemes(wordMarks));
        }
        catch (Exception ex) when (ex is InvalidOperationException or ArgumentException or FormatException)
        {
            return TiPhonemeResult.Failure(TiStatus.BadParam, $"{Name}: {ex.Message}");
        }
    }

    private sealed record Item(TokenKind Kind, string Text, int Start, int Length, bool AfterHyphen);

    /// <summary>The phrase's words, plain, up to and including item <paramref name="index"/>; <paramref name="at"/> is its position.</summary>
    private static List<string> PlainWords(List<Item> items, int index, out int at)
    {
        var words = new List<string>(index + 1);
        for (var k = 0; k <= index; k++)
        {
            if (items[k].Kind != TokenKind.Word) { words.Clear(); continue; } // a Latin word breaks the context
            words.Add(RussianLetters.ParseMarked(items[k].Text).Letters);
        }
        at = words.Count - 1;
        return words;
    }

    public RussianAnalysis Analyze(string text)
    {
        ArgumentNullException.ThrowIfNull(text);
        var warnings = new List<string>();
        var phrases = new List<AnalyzedPhrase>();
        var sentenceWords = new List<string>();
        var current = new List<Item>();

        foreach (var token in new NumberReader(_options.Nouns).Expand(text, Tokenizer.Tokenize(text)))
        {
            switch (token.Kind)
            {
                case TokenKind.Number: // not left by the reader, but harmless
                    foreach (var word in NumberSpeller.Spell(token.Text))
                        current.Add(new Item(TokenKind.Word, word, token.Start, token.Length, false));
                    break;
                case TokenKind.Symbol:
                    current.Add(new Item(TokenKind.Word, token.Text, token.Start, token.Length, false));
                    break;
                case TokenKind.Boundary:
                    ClosePhrase(token.Text);
                    break;
                default:
                    current.Add(new Item(token.Kind, token.Text, token.Start, token.Length, token.AfterHyphen));
                    break;
            }
        }
        ClosePhrase(null);
        foreach (var source in _options.Dictionaries.OfType<LazyStressSource>())
            if (source.LoadError is { } error)
                warnings.Add($"Словарь ударений недоступен: {error}");
        if (_options.Nouns is LazyNounLexicon { LoadError: { } nounError })
            warnings.Add($"Словарь существительных недоступен: {nounError}");
        if (_options.Predictor is LazyStressPredictor { LoadError: { } predictorError })
            warnings.Add($"Модель ударений недоступна: {predictorError}");
        if (_options.Homographs is LazyHomographSource { LoadError: { } homographError })
            warnings.Add($"Таблица омографов недоступна: {homographError}");
        return new RussianAnalysis(phrases, warnings);

        void ClosePhrase(string? boundary)
        {
            sentenceWords.AddRange(current.Where(i => i.Kind == TokenKind.Word)
                .Select(i => RussianLetters.ParseMarked(i.Text).Letters));
            if (current.Count > 0)
            {
                var type = PhraseClassifier.Classify(sentenceWords, boundary);
                phrases.Add(new AnalyzedPhrase(AnalyzePhrase(current, warnings), type));
            }
            if (boundary is not ",") sentenceWords.Clear();
            current = [];
        }
    }

    private List<AnalyzedWord> AnalyzePhrase(List<Item> items, List<string> warnings)
    {
        var words = new AnalyzedWord?[items.Count];

        // Stress every Cyrillic word, deciding which ones are clitics.
        var stressed = new StressedWord?[items.Count];
        var proclitic = new bool[items.Count];
        var enclitic = new bool[items.Count];
        for (var i = 0; i < items.Count; i++)
        {
            if (items[i].Kind != TokenKind.Word) continue;
            var plain = RussianLetters.ParseMarked(items[i].Text).Letters;
            // A proclitic leans on the next word, hyphenated or not: "в доме", "по-русски", "во-первых".
            var nextIsWord = i + 1 < items.Count && items[i + 1].Kind == TokenKind.Word;
            var prevIsWord = i > 0 && items[i - 1].Kind == TokenKind.Word;
            proclitic[i] = nextIsWord && Clitics.Proclitics.Contains(plain);
            enclitic[i] = prevIsWord && (items[i].AfterHyphen
                ? Clitics.HyphenEnclitics.Contains(plain)
                : Clitics.Enclitics.Contains(plain));
            var unstressed = proclitic[i] || enclitic[i] || Clitics.Unstressed.Contains(plain);
            stressed[i] = _stress.Resolve(items[i].Text, unstressed);
            if (stressed[i]!.Source is StressSource.Dictionary or StressSource.Homograph
                && _options.Homographs?.Find(stressed[i]!.Letters) is { } readings
                && ContextualStress.Choose(stressed[i]!, readings,
                    ContextualStress.Expected(PlainWords(items, i, out var at), at, _options.Nouns)) is { } chosen)
                stressed[i] = chosen;
            if (stressed[i]!.Source == StressSource.Predicted)
                warnings.Add($"Ударение угадано: {stressed[i]!.Marked}");
            else if (stressed[i]!.Source == StressSource.Homograph)
                warnings.Add($"Омограф: {stressed[i]!.Marked} (также {string.Join(", ", stressed[i]!.Alternatives)})");
        }

        // Phonetic words: proclitics join the next word, enclitics the previous one.
        var groups = new List<List<int>>();
        var open = false;
        for (var i = 0; i < items.Count; i++)
        {
            if (items[i].Kind != TokenKind.Word) { open = false; continue; }
            if (open) groups[^1].Add(i);
            else if (enclitic[i] && groups.Count > 0 && groups[^1][^1] == i - 1) groups[^1].Add(i);
            else groups.Add([i]);
            open = proclitic[i];
        }

        foreach (var group in groups)
        {
            var phones = RussianG2P.Convert(group.Select(i => stressed[i]!).ToList());
            for (var k = 0; k < group.Count; k++)
            {
                var i = group[k];
                var own = phones.Where(p => p.Word == k).ToList();
                words[i] = new AnalyzedWord(items[i].Start, items[i].Length, stressed[i]!.Marked, stressed[i]!.Source,
                    own, own.Count == 0 ? "" : SoftVoicePhonemeWriter.WriteWord(own, _options.Carrier));
            }
        }

        for (var i = 0; i < items.Count; i++)
        {
            if (items[i].Kind != TokenKind.Latin) continue;
            var foreign = _options.LatinPhonemizer?.Invoke(items[i].Text);
            var adapted = foreign is null ? null : SoftVoicePhonemeWriter.AdaptForeign(foreign, _options.Carrier);
            if (adapted is null) warnings.Add($"Латиница пропущена: {items[i].Text}");
            words[i] = new AnalyzedWord(items[i].Start, items[i].Length, items[i].Text, null, [], adapted ?? "");
        }

        return words.OfType<AnalyzedWord>().ToList();
    }
}
