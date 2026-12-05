namespace TiSpeech.Russian.Prosody;

public enum PhraseType
{
    /// <summary>Ends a sentence with a fall: '.' or '!'.</summary>
    Statement,
    /// <summary>A yes/no question: the carrier's rising '?'.</summary>
    YesNoQuestion,
    /// <summary>A question with a question word, which falls in Russian (ИК-2).</summary>
    WhQuestion,
    /// <summary>A phrase inside a sentence: comma, dash, colon.</summary>
    Continuation,
    /// <summary>The text ends without punctuation.</summary>
    Open,
}

/// <summary>
/// Chooses the SoftVoice punctuation that gives each phrase the intonation it
/// has in Russian (architecture section 4.4). The engine draws intonation
/// from '.', '?' and ',' in the phoneme string; a question with a question
/// word is sent as '.', because a carrier's rising '?' sounds foreign there.
/// </summary>
public static class PhraseClassifier
{
    private static readonly HashSet<string> QuestionWords =
    [
        "кто", "кого", "кому", "кем", "ком", "что", "чего", "чему", "чем", "где", "куда", "откуда", "когда",
        "почему", "зачем", "отчего", "как", "каков", "какой", "какая", "какое", "какие", "какого", "какую",
        "каких", "каким", "какими", "сколько", "скольких", "чей", "чья", "чьё", "чье", "чьи", "который",
        "которая", "которое", "которые", "докуда", "насколько",
    ];

    /// <param name="sentenceWords">Lower-case words of the sentence the phrase closes, in order.</param>
    /// <param name="boundary">The text's punctuation: ".", "!", "?", "," or null at the end of the text.</param>
    public static PhraseType Classify(IReadOnlyList<string> sentenceWords, string? boundary)
    {
        switch (boundary)
        {
            case null: return PhraseType.Open;
            case ",": return PhraseType.Continuation;
            case "?":
                if (sentenceWords.Contains("ли")) return PhraseType.YesNoQuestion;
                // The question word opens the question, perhaps after a conjunction: "а где", "и как".
                var opening = sentenceWords.SkipWhile(w => w is "а" or "и" or "но" or "ну").Take(2);
                return opening.Any(QuestionWords.Contains) ? PhraseType.WhQuestion : PhraseType.YesNoQuestion;
            default: return PhraseType.Statement;
        }
    }

    /// <summary>The punctuation written into the phoneme string, or null.</summary>
    public static string? SoftVoiceMark(PhraseType type) => type switch
    {
        PhraseType.Statement or PhraseType.WhQuestion => ".",
        PhraseType.YesNoQuestion => "?",
        PhraseType.Continuation => ",",
        _ => null,
    };
}
