using System.Text;

namespace TiSpeech.Russian.Text;

public enum TokenKind
{
    /// <summary>Cyrillic word (or one part of a hyphenated word); text is lower case with '+' stress marks.</summary>
    Word,
    /// <summary>Run of Latin letters, kept as written.</summary>
    Latin,
    /// <summary>Run of digits.</summary>
    Number,
    /// <summary>Phrase boundary: '.', '?', '!' or ','.</summary>
    Boundary,
    /// <summary>A symbol read as a word, e.g. "%" or "№"; text is the Russian word.</summary>
    Symbol,
}

/// <param name="Start">UTF-16 index of the token in the original text.</param>
/// <param name="AfterHyphen">A word part that follows a hyphen inside one word, like "то" in "кто-то".</param>
public sealed record Token(TokenKind Kind, string Text, int Start, int Length, bool AfterHyphen = false);

/// <summary>
/// Splits text into words, numbers, Latin runs and phrase boundaries, keeping
/// every token's position in the original text (for word events). Stress
/// written as a combining accent (U+0301) or as '+' before a vowel becomes
/// the internal '+' mark.
/// </summary>
public static class Tokenizer
{
    public static List<Token> Tokenize(string text)
    {
        var tokens = new List<Token>();
        var i = 0;
        while (i < text.Length)
        {
            var c = text[i];
            if (IsWordStart(text, i))
            {
                i = ReadWord(text, i, tokens);
            }
            else if (RussianLetters.IsLatin(c))
            {
                var start = i;
                while (i < text.Length && (RussianLetters.IsLatin(text[i])
                       || (text[i] == '\'' && i + 1 < text.Length && RussianLetters.IsLatin(text[i + 1]))))
                    i++;
                tokens.Add(new Token(TokenKind.Latin, text[start..i], start, i - start));
            }
            else if (char.IsAsciiDigit(c))
            {
                var start = i;
                while (i < text.Length && char.IsAsciiDigit(text[i])) i++;
                tokens.Add(new Token(TokenKind.Number, text[start..i], start, i - start));
            }
            else
            {
                var boundary = c switch
                {
                    '.' or '…' => ".",
                    '!' => "!",
                    '?' => "?",
                    ',' or ';' or ':' or '—' or '–' or '(' or ')' => ",",
                    // A hyphen standing alone between spaces is a dash.
                    '-' when (i == 0 || char.IsWhiteSpace(text[i - 1])) => ",",
                    _ => null,
                };
                var symbol = c switch
                {
                    '%' => "процентов", '№' => "номер", '&' => "и", '$' => "долларов", '€' => "евро", '₽' => "рублей",
                    _ => null,
                };
                if (boundary is not null)
                {
                    // Collapse runs like "?!" or "..." into the first boundary.
                    var start = i;
                    while (i + 1 < text.Length && text[i + 1] is '.' or '!' or '?' or '…') i++;
                    if (boundary == "!" && text[start..(i + 1)].Contains('?')) boundary = "?";
                    tokens.Add(new Token(TokenKind.Boundary, boundary, start, i + 1 - start));
                }
                else if (symbol is not null)
                    tokens.Add(new Token(TokenKind.Symbol, symbol, i, 1));
                i++;
            }
        }
        return tokens;
    }

    private static bool IsWordStart(string text, int i) =>
        RussianLetters.IsCyrillic(text[i])
        || (text[i] == RussianLetters.StressMark && i + 1 < text.Length
            && RussianLetters.IsVowel(RussianLetters.ToLower(text[i + 1])));

    /// <summary>Reads one word, splitting it at inner hyphens into parts.</summary>
    private static int ReadWord(string text, int i, List<Token> tokens)
    {
        var part = new StringBuilder();
        var partStart = i;
        var afterHyphen = false;
        while (i < text.Length)
        {
            var c = text[i];
            if (RussianLetters.IsCyrillic(c))
            {
                AppendLetter(part, c);
                i++;
            }
            else if (c == RussianLetters.StressMark && IsWordStart(text, i))
            {
                part.Append(RussianLetters.StressMark);
                i++;
            }
            else if (RussianLetters.IsCombiningMark(c))
            {
                ApplyCombining(part, c);
                i++;
            }
            else if (c is '-' or '‐' or '‑' && i + 1 < text.Length && IsWordStart(text, i + 1) && part.Length > 0)
            {
                Flush();
                afterHyphen = true;
                i++;
                partStart = i;
            }
            else break;
        }
        Flush();
        return i;

        void Flush()
        {
            if (part.Length > 0)
                tokens.Add(new Token(TokenKind.Word, part.ToString(), partStart, i - partStart, afterHyphen));
            part.Clear();
        }
    }

    private static void AppendLetter(StringBuilder part, char c)
    {
        switch (c)
        {
            // Precomposed е and и with a grave accent are stress marks too.
            case 'ѐ' or 'Ѐ': part.Append(RussianLetters.StressMark).Append('е'); break;
            case 'ѝ' or 'Ѝ': part.Append(RussianLetters.StressMark).Append('и'); break;
            default: part.Append(RussianLetters.ToLower(c)); break;
        }
    }

    /// <summary>Folds a combining mark into the letter before it.</summary>
    private static void ApplyCombining(StringBuilder part, char mark)
    {
        if (part.Length == 0) return;
        var last = part.Length - 1;
        switch (mark)
        {
            case '́' or '̀' when RussianLetters.IsVowel(part[last]):
                if (last == 0 || part[last - 1] != RussianLetters.StressMark)
                    part.Insert(last, RussianLetters.StressMark);
                break;
            case '̈' when part[last] == 'е':
                part[last] = 'ё';
                break;
            case '̆' when part[last] == 'и':
                part[last] = 'й';
                break;
        }
    }
}
