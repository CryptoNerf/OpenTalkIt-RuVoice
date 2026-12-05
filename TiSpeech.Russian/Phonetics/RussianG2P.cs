using TiSpeech.Russian.Stress;

namespace TiSpeech.Russian.Phonetics;

/// <summary>
/// Grapheme-to-phone conversion for one phonetic word: a stressed word with
/// the unstressed prepositions and particles leaning on it ("в доме",
/// "сказал бы"). Clitics share the word's voicing assimilation and vowel
/// reduction, which is why they are converted together.
///
/// The rules run in a fixed order (architecture section 4.3):
/// lexical rewrites, letters to phones with softness, voicing assimilation and
/// final devoicing, then vowel reduction relative to the stress.
/// </summary>
public static class RussianG2P
{
    private enum VowelClass : byte { A, O, U, E, I, Y }

    private sealed class Seg
    {
        public bool IsVowel;
        public RuPhone Consonant;
        public VowelClass Vowel;
        public bool Stressed;
        public int Word;
        public RuPhone Result;
    }

    /// <summary>A rewrite of consonant letters in context: only <c>Target</c> changes.</summary>
    private sealed record Rewrite(string Pre, string Target, string Replacement, string Post, bool AtEnd = false,
        Func<string, bool>? When = null);

    private static readonly HashSet<string> GenitiveGoExceptions =
        ["много", "немного", "строго", "нестрого", "убого", "дорого", "недорого", "итого", "полого", "отлого"];

    private static readonly HashSet<string> ChnAsShn =
        ["конечно", "скучно", "скучный", "скучная", "скучное", "нарочно", "яичница", "яичницу", "яичницы",
         "скворечник", "прачечная", "горчичник", "пустячный"];

    private static readonly Rewrite[] Rewrites =
    [
        // -ого/-его and сегодня: г is read [в].
        new("о", "г", "в", "о", AtEnd: true, When: w => !GenitiveGoExceptions.Contains(w)),
        new("е", "г", "в", "о", AtEnd: true),
        new("се", "г", "в", "одн"),
        // что, чтобы, ничто: [шт].
        new("", "ч", "ш", "т", When: w => w is "что" or "чтобы" or "чтоб" || w.EndsWith("что", StringComparison.Ordinal)),
        new("", "ч", "ш", "н", When: ChnAsShn.Contains),
        // -тся/-ться: [ца].
        new("", "тьс", "ц", "я", AtEnd: true),
        new("", "тс", "ц", "я", AtEnd: true),
        // сч, зч, жч: [щ].
        new("", "сч", "щ", ""), new("", "зч", "щ", ""), new("", "жч", "щ", ""),
        // Unpronounced consonants.
        new("с", "т", "", "н"), new("з", "д", "", "н"), new("", "л", "", "нц"), new("р", "д", "", "ц"),
        new("у", "в", "", "ств"), new("а", "в", "", "ств"),
        new("н", "д", "", "ск"), new("н", "т", "", "ск"), new("с", "т", "", "лив"),
        // мягкий, мягче: [хк], [хч].
        new("", "г", "х", "к"), new("", "г", "х", "ч"),
    ];

    /// <summary>Converts the words of one phonetic word; each token carries its word's index.</summary>
    public static List<PhoneToken> Convert(IReadOnlyList<StressedWord> words)
    {
        var segs = new List<Seg>();
        for (var w = 0; w < words.Count; w++)
            AppendWord(segs, ApplyRewrites(words[w]), w);

        AssimilateVoicing(segs);
        CollapseDoubles(segs);
        Reduce(segs);

        return segs.Select(s => new PhoneToken(s.IsVowel ? s.Result : s.Consonant,
            s.IsVowel && s.Stressed ? StressLevel.Primary : StressLevel.None, s.Word)).ToList();
    }

    private static List<(char Letter, bool Stressed)> ApplyRewrites(StressedWord word)
    {
        var letters = word.Letters.Select((c, i) => (c, i == word.Stress)).ToList();
        var plain = word.Letters;
        foreach (var rule in Rewrites)
        {
            if (rule.When is not null && !rule.When(plain)) continue;
            var text = new string(letters.Select(l => l.Item1).ToArray());
            var pattern = rule.Pre + rule.Target + rule.Post;
            var at = rule.AtEnd
                ? (text.EndsWith(pattern, StringComparison.Ordinal) ? text.Length - pattern.Length : -1)
                : text.IndexOf(pattern, StringComparison.Ordinal);
            while (at >= 0)
            {
                var start = at + rule.Pre.Length;
                letters.RemoveRange(start, rule.Target.Length);
                letters.InsertRange(start, rule.Replacement.Select(c => (c, false)));
                if (rule.AtEnd) break;
                text = new string(letters.Select(l => l.Item1).ToArray());
                at = text.IndexOf(pattern, start + rule.Replacement.Length, StringComparison.Ordinal);
            }
        }
        return letters;
    }

    private static RuPhone? ConsonantFor(char c) => c switch
    {
        'б' => RuPhone.B, 'в' => RuPhone.V, 'г' => RuPhone.G, 'д' => RuPhone.D, 'ж' => RuPhone.Zh,
        'з' => RuPhone.Z, 'к' => RuPhone.K, 'л' => RuPhone.L, 'м' => RuPhone.M, 'н' => RuPhone.N,
        'п' => RuPhone.P, 'р' => RuPhone.R, 'с' => RuPhone.S, 'т' => RuPhone.T, 'ф' => RuPhone.F,
        'х' => RuPhone.X, 'ц' => RuPhone.Ts, 'ч' => RuPhone.Ch, 'ш' => RuPhone.Sh, 'щ' => RuPhone.Shch,
        'й' => RuPhone.J,
        _ => null,
    };

    private static void AppendWord(List<Seg> segs, List<(char Letter, bool Stressed)> letters, int word)
    {
        // After ь or ъ an iotated vowel starts with [j]: семья, подъезд, воробьи.
        var separated = false;
        for (var j = 0; j < letters.Count; j++)
        {
            var (c, stressed) = letters[j];
            var last = segs.Count > 0 ? segs[^1] : null;
            var afterOwnConsonant = j > 0 && last is { IsVowel: false } && last.Word == word && !separated;

            if (ConsonantFor(c) is { } consonant)
            {
                segs.Add(new Seg { Consonant = consonant, Word = word });
                separated = false;
                continue;
            }
            switch (c)
            {
                case 'ь':
                    if (last is { IsVowel: false } && last.Word == word) last.Consonant = last.Consonant.Soften();
                    separated = true;
                    continue;
                case 'ъ':
                    separated = true;
                    continue;
            }

            VowelClass vowel;
            switch (c)
            {
                case 'а': vowel = VowelClass.A; break;
                case 'о': vowel = VowelClass.O; break;
                case 'у': vowel = VowelClass.U; break;
                case 'ы': vowel = VowelClass.Y; break;
                case 'э': vowel = VowelClass.E; break;
                case 'е' or 'ё' or 'ю' or 'я':
                    vowel = c switch { 'е' => VowelClass.E, 'ё' => VowelClass.O, 'ю' => VowelClass.U, _ => VowelClass.A };
                    if (afterOwnConsonant) last!.Consonant = last.Consonant.Soften();
                    else segs.Add(new Seg { Consonant = RuPhone.J, Word = word });
                    break;
                case 'и':
                    vowel = VowelClass.I;
                    if (afterOwnConsonant)
                    {
                        if (last!.Consonant.IsHardOnly()) vowel = VowelClass.Y;
                        else last.Consonant = last.Consonant.Soften();
                    }
                    else if (separated) segs.Add(new Seg { Consonant = RuPhone.J, Word = word });
                    else if (j == 0 && last is { IsVowel: false } && !last.Consonant.IsSoft())
                        vowel = VowelClass.Y; // в игре [vɨ], с Иваном [sɨ]
                    break;
                default:
                    continue; // letters outside Russian are skipped
            }
            segs.Add(new Seg { IsVowel = true, Vowel = vowel, Stressed = stressed, Word = word });
            separated = false;
        }
    }

    /// <summary>
    /// Regressive voicing assimilation and final devoicing, right to left so a
    /// whole obstruent cluster follows its last member. в/вь assimilate but
    /// never trigger: твой [tv], but в саду [fs].
    /// </summary>
    private static void AssimilateVoicing(List<Seg> segs)
    {
        for (var i = segs.Count - 1; i >= 0; i--)
        {
            var s = segs[i];
            if (s.IsVowel || !s.Consonant.IsObstruent()) continue;
            if (i == segs.Count - 1)
            {
                s.Consonant = s.Consonant.Devoice();
                continue;
            }
            var next = segs[i + 1];
            if (next.IsVowel || !next.Consonant.IsObstruent()) continue;
            if (next.Consonant.IsVoicedObstruent())
            {
                if (next.Consonant.Harden() != RuPhone.V) s.Consonant = s.Consonant.Voice();
            }
            else
                s.Consonant = s.Consonant.Devoice();
        }
    }

    /// <summary>Double consonants are read single: касса, с сыром.</summary>
    private static void CollapseDoubles(List<Seg> segs)
    {
        for (var i = segs.Count - 1; i > 0; i--)
        {
            if (segs[i].IsVowel || segs[i - 1].IsVowel) continue;
            if (segs[i].Consonant.Harden() != segs[i - 1].Consonant.Harden()) continue;
            // Keep the second: it carries the softness before the vowel (ссылка,
            // с сестрой), and it belongs to the content word rather than the clitic.
            segs[i].Word = Math.Max(segs[i].Word, segs[i - 1].Word);
            segs.RemoveAt(i - 1);
        }
    }

    /// <summary>
    /// Unstressed vowels: аканье ([ɐ] in the first pretonic syllable and at
    /// the start, [ə] elsewhere), иканье ([ɪ] after soft consonants), and [ɨ]
    /// for е and и after ж ш ц.
    /// </summary>
    private static void Reduce(List<Seg> segs)
    {
        var vowels = segs.Select((s, i) => (s, i)).Where(x => x.s.IsVowel).ToList();
        for (var v = 0; v < vowels.Count; v++)
        {
            var (s, index) = vowels[v];
            var prev = index > 0 ? segs[index - 1] : null;
            var prevSoft = prev is { IsVowel: false } && prev.Consonant.IsSoft();
            var prevHardOnly = prev is { IsVowel: false } && prev.Consonant.IsHardOnly();

            if (s.Stressed)
            {
                s.Result = s.Vowel switch
                {
                    VowelClass.A => RuPhone.A, VowelClass.O => RuPhone.O, VowelClass.U => RuPhone.U,
                    VowelClass.E => RuPhone.E, VowelClass.Y => RuPhone.Y,
                    _ => prevHardOnly ? RuPhone.Y : RuPhone.I,
                };
                continue;
            }

            var firstPretonic = v + 1 < vowels.Count && vowels[v + 1].s.Stressed;
            var posttonic = vowels.Take(v).Any(x => x.s.Stressed);
            var wordInitial = index == 0;
            var wordFinal = index == segs.Count - 1;
            s.Result = s.Vowel switch
            {
                VowelClass.U => RuPhone.U,
                VowelClass.Y => RuPhone.Y,
                VowelClass.I => prevHardOnly ? RuPhone.Y : RuPhone.Ih,
                // жена [ɨ] before the stress, сердце [ə] after it.
                VowelClass.E when prevHardOnly => posttonic ? RuPhone.Schwa : RuPhone.Y,
                VowelClass.E => RuPhone.Ih,
                // а, я, о after a soft consonant or [j]: часы [ɪ], but final неделя [ə].
                VowelClass.A or VowelClass.O when prevSoft => wordFinal ? RuPhone.Schwa : RuPhone.Ih,
                _ => firstPretonic || wordInitial ? RuPhone.Ah : RuPhone.Schwa,
            };
        }
    }
}
