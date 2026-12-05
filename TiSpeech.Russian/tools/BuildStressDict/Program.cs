using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using TiSpeech.Russian.Grammar;
using TiSpeech.Russian.Stress;
using TiSpeech.Russian.Text;

// build-stress-dict DUMP.jsonl[.gz] OUT.dict [--nouns NOUNS.dict] [--source-url URL] [--report REPORT.tsv]
//
// DUMP is kaikki.org's wiktextract of English Wiktionary's Russian entries
// (https://kaikki.org/dictionary/Russian/). Every headword and inflected form
// written with an acute accent (or ё) becomes a key with its stressed vowel.
// Writes OUT.dict and, next to it, OUT's manifest (.manifest.json) with the
// source's SHA-256, licence and counts. --report lists every key with all its
// readings and their counts, for reviewing homographs. --nouns also writes
// the noun lexicon (case, number, gender, animacy of every noun form) that
// number agreement reads.
const string usage = "usage: build-stress-dict DUMP.jsonl[.gz] OUT.dict [--nouns NOUNS.dict] [--suffixes SUFFIXES.dict] [--source-url URL] [--report REPORT.tsv]";

string? sourceUrl = null, reportPath = null, nounsPath = null, suffixPath = null;
var positional = new List<string>();
for (var i = 0; i < args.Length; i++)
{
    switch (args[i])
    {
        case "--source-url": sourceUrl = args[++i]; break;
        case "--report": reportPath = args[++i]; break;
        case "--nouns": nounsPath = args[++i]; break;
        case "--suffixes": suffixPath = args[++i]; break;
        default: positional.Add(args[i]); break;
    }
}
if (positional.Count != 2)
{
    Console.Error.WriteLine(usage);
    return 2;
}
var (dumpPath, outPath) = (positional[0], positional[1]);

// Form tags that are not Russian words.
string[] ignoredTags = ["romanization", "inflection-template", "class", "table-tags"];

// key → reading → number of times Wiktionary writes it.
var counts = new Dictionary<string, Dictionary<StressVariant, int>>(StringComparer.Ordinal);
// Parts of multiword forms already counted for the current entry: "сло́ва" in
// the twelve rows of "свобода сло́ва" counts once.
var partsSeen = new HashSet<string>(StringComparer.Ordinal);
var nouns = new Dictionary<string, NounInfo>(StringComparer.Ordinal);
// (key, reading) → the noun (case, number) bits it is written under: which stress is which form.
var nounReadings = new Dictionary<(string Key, StressVariant Reading), ushort>();
int entries = 0, skippedChars = 0, skippedUnmarked = 0;

using (var file = File.OpenRead(dumpPath))
using (var input = dumpPath.EndsWith(".gz", StringComparison.Ordinal) ? new GZipStream(file, CompressionMode.Decompress) : (Stream)file)
using (var reader = new StreamReader(input, Encoding.UTF8))
{
    while (reader.ReadLine() is { } line)
    {
        if (line.Length == 0) continue;
        var entry = JsonNode.Parse(line)!.AsObject();
        if ((string?)entry["lang_code"] != "ru") continue;
        entries++;
        partsSeen.Clear();
        AddForm((string?)entry["word"]);
        if (entry["forms"] is JsonArray forms)
        {
            foreach (var form in forms)
            {
                var tags = Tags(form);
                if (!tags.Any(ignoredTags.Contains)) AddForm((string?)form?["form"]);
            }
            if ((string?)entry["pos"] == "noun") AddNoun(forms);
        }
    }
}

static string[] Tags(JsonNode? form) => form?["tags"]?.AsArray().Select(t => (string?)t ?? "").ToArray() ?? [];

// One noun lemma: gender and animacy from its canonical form, then every
// form of its declension table under its case and number.
void AddNoun(JsonArray forms)
{
    var flags = NounFlags.None;
    foreach (var form in forms)
    {
        var tags = Tags(form);
        if (!tags.Contains("canonical")) continue;
        if (tags.Contains("masculine")) flags |= NounFlags.Masculine;
        if (tags.Contains("feminine")) flags |= NounFlags.Feminine;
        if (tags.Contains("neuter")) flags |= NounFlags.Neuter;
        if (tags.Contains("animate")) flags |= NounFlags.Animate;
        if (tags.Contains("inanimate")) flags |= NounFlags.Inanimate;
        if (tags.Contains("plural")) flags |= NounFlags.PluralOnly;
    }
    foreach (var form in forms)
    {
        var tags = Tags(form);
        if (tags.Contains("dated") || tags.Contains("alternative")) continue;
        Case? @case = tags switch
        {
            _ when tags.Contains("nominative") => Case.Nominative,
            _ when tags.Contains("genitive") => Case.Genitive,
            _ when tags.Contains("dative") => Case.Dative,
            _ when tags.Contains("accusative") => Case.Accusative,
            _ when tags.Contains("instrumental") => Case.Instrumental,
            _ when tags.Contains("prepositional") || tags.Contains("locative") => Case.Prepositional,
            _ => null,
        };
        bool? plural = tags.Contains("plural") ? true : tags.Contains("singular") ? false : null;
        if (@case is null || plural is null) continue;
        // A multiword noun ("свобода сло́ва") declines its head only: the other
        // words are not the case of the row. Only "в году́" (the locative
        // listed with its preposition) is one noun form.
        var words = ((string?)form?["form"] ?? "").Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (words.Length == 2 && tags.Contains("locative") && words[0] is "в" or "во" or "на") words = words[1..];
        if (words.Length != 1) continue;
        var written = words[0];
        if (written is null || Split(written) is not var (spelled, stresses)) continue;
        var key = RussianLetters.Key(spelled);
        var bit = (ushort)NounInfo.Bit(@case.Value, plural.Value);
        var info = new NounInfo(bit, flags);
        nouns[key] = nouns.TryGetValue(key, out var known) ? known.Merge(info) : info;
        ImplicitStress(spelled, stresses);
        foreach (var stress in stresses.Distinct())
        {
            var reading = new StressVariant(stress, spelled[stress] == 'ё');
            nounReadings[(key, reading)] = (ushort)(nounReadings.GetValueOrDefault((key, reading)) | bit);
        }
    }
}

void AddForm(string? form)
{
    if (string.IsNullOrWhiteSpace(form)) return;
    var parts = form.Replace('-', ' ').Split(' ', StringSplitOptions.RemoveEmptyEntries);
    // A part of a compound or phrase only counts when it carries its own
    // accent: "тёмно" in "тёмно-си́ний" is not the adverb "темно́".
    foreach (var part in parts)
        if (parts.Length == 1 || partsSeen.Add(part)) AddWord(part, needsAccent: parts.Length > 1);
}

// Letters (lower case, ё kept) and the indices of the vowels marked with an
// acute accent; null when the word has letters outside а..я, ё.
static (string Spelled, List<int> Stresses)? Split(string word)
{
    var text = word.Normalize(NormalizationForm.FormD).ToLowerInvariant()
        .Replace("е\u0308", "ё").Replace("и\u0306", "й");
    var letters = new StringBuilder();
    var stresses = new List<int>();
    foreach (var c in text)
    {
        if (c == '\u0301')
        {
            if (letters.Length > 0 && RussianLetters.IsVowel(letters[^1])) stresses.Add(letters.Length - 1);
        }
        else if (c == '\u0300') { } // secondary stress
        else if (c is >= 'а' and <= 'я' or 'ё') letters.Append(c);
        else return null;
    }
    var spelled = letters.ToString();
    if (spelled.Length == 0 || spelled.Length > 64 || spelled[^1] == 'ъ') return null; // pre-1918 spellings end in ъ
    return (spelled, stresses);
}

// An unmarked word is still stressed when it has ё or a single vowel.
static void ImplicitStress(string spelled, List<int> stresses)
{
    if (stresses.Count > 0) return;
    var yo = spelled.LastIndexOf('ё');
    if (yo >= 0) stresses.Add(yo);
    else if (RussianLetters.CountVowels(spelled) == 1) stresses.Add(spelled.IndexOf(spelled.First(RussianLetters.IsVowel)));
}

void AddWord(string word, bool needsAccent)
{
    if (Split(word) is not var (spelled, stresses)) { skippedChars++; return; }
    if (!needsAccent) ImplicitStress(spelled, stresses);
    if (stresses.Count == 0) { skippedUnmarked++; return; }

    var key = RussianLetters.Key(spelled);
    if (!counts.TryGetValue(key, out var readings)) counts[key] = readings = [];
    foreach (var stress in stresses.Distinct())
    {
        var reading = new StressVariant(stress, spelled[stress] == 'ё');
        readings[reading] = readings.GetValueOrDefault(reading) + 1;
    }
}

// Default reading: the one Wiktionary writes most often; on a tie the one
// without ё (the text did not write it), then the later stress. Readings
// written less than a fifth as often as the default are dropped as noise
// (a dialectal or obsolete stress in one table).
var dictionary = new List<KeyValuePair<string, IReadOnlyList<StressVariant>>>(counts.Count);
var homographs = 0;
foreach (var (key, readings) in counts)
{
    var ordered = readings.OrderByDescending(r => r.Value).ThenBy(r => r.Key.Yo).ThenByDescending(r => r.Key.Stress).ToList();
    var kept = ordered.Where(r => r.Value * 5 >= ordered[0].Value).Select(r => r.Key).ToList();
    if (kept.Count > 1) homographs++;
    dictionary.Add(new(key, kept));
}

// Noun homographs whose readings are different forms ("руки": р+уки nominative
// plural, рук+и genitive singular), for choosing a reading from context.
var nounHomographs = new List<KeyValuePair<string, IReadOnlyList<HomographReading>>>();
foreach (var (key, kept) in dictionary)
{
    if (kept.Count < 2) continue;
    var readings = kept.Select(r => new HomographReading(r, nounReadings.GetValueOrDefault((key, r)))).ToList();
    if (readings.Count(r => r.Forms != 0) >= 2 && readings.Select(r => r.Forms).Distinct().Count() > 1)
        nounHomographs.Add(new(key, readings));
}

Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(outPath))!);
using (var output = File.Create(outPath))
    CompactStressDictionary.Write(output, dictionary);

if (nounsPath is not null)
{
    using (var output = File.Create(nounsPath))
        NounLexicon.Write(output, nouns);
    Console.WriteLine($"{nouns.Count} noun forms, {new FileInfo(nounsPath).Length / 1024} KiB → {nounsPath}");
    var homographPath = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(nounsPath))!, HomographTable.ResourceFile);
    using (var output = File.Create(homographPath))
        HomographTable.Write(output, nounHomographs);
    Console.WriteLine($"{nounHomographs.Count} noun homographs, {new FileInfo(homographPath).Length / 1024} KiB → {homographPath}");
}

if (suffixPath is not null)
{
    // Measure on a held-out tenth first: trained on the rest, how often is the
    // default reading of an unseen form guessed right, against the old rules?
    // Held out by the first five letters, so the forms of one word (книга,
    // книгами…) are all in or all out: the test words are really unseen.
    static bool Held(string key) =>
        key[..Math.Min(5, key.Length)].Aggregate(2166136261u, (h, c) => (h ^ c) * 16777619u) % 10 == 0; // FNV-1a
    var heldOut = dictionary.Where(e => Held(e.Key) && RussianLetters.CountVowels(e.Key) > 1).ToList();
    var trial = SuffixModel(dictionary.Where(e => !Held(e.Key)));
    int modelRight = 0, rulesRight = 0, penultimateRight = 0;
    foreach (var (key, readings) in heldOut)
    {
        var truth = readings[0].Stress;
        if (Predict(trial, key) == truth) modelRight++;
        if (StressPredictor.Predict(key) == truth) rulesRight++;
        if (VowelIndexFromEnd(key, 2) == truth) penultimateRight++;
    }
    Console.WriteLine($"held-out forms {heldOut.Count}: suffix model {100.0 * modelRight / heldOut.Count:F1}%, " +
                      $"old rules {100.0 * rulesRight / heldOut.Count:F1}%, penultimate {100.0 * penultimateRight / heldOut.Count:F1}%");

    var model = SuffixModel(dictionary);
    using (var output = File.Create(suffixPath))
        SuffixStressModel.Write(output, model.Select(m => new KeyValuePair<string, byte>(SuffixStressModel.Reverse(m.Key), m.Value)));
    Console.WriteLine($"{model.Count} endings, {new FileInfo(suffixPath).Length / 1024} KiB → {suffixPath}");
}

// Endings → stressed vowel from the end, keeping only endings seen in at
// least 5 forms and whose answer differs from their one-shorter ending's.
static Dictionary<string, byte> SuffixModel(IEnumerable<KeyValuePair<string, IReadOnlyList<StressVariant>>> entries)
{
    var stats = new Dictionary<string, Dictionary<byte, int>>(StringComparer.Ordinal);
    foreach (var (key, readings) in entries)
    {
        var fromEnd = (byte)key[readings[0].Stress..].Count(RussianLetters.IsVowel);
        for (var length = 1; length <= SuffixStressModel.MaxSuffix && length < key.Length; length++)
        {
            var ending = key[^length..];
            if (!stats.TryGetValue(ending, out var counts)) stats[ending] = counts = [];
            counts[fromEnd] = counts.GetValueOrDefault(fromEnd) + 1;
        }
    }
    var model = new Dictionary<string, byte>(StringComparer.Ordinal);
    var effective = new Dictionary<string, byte>(StringComparer.Ordinal);
    foreach (var ending in stats.Keys.OrderBy(e => e.Length))
    {
        var counts = stats[ending];
        var parent = ending.Length > 1 && effective.TryGetValue(ending[1..], out var p) ? p : (byte)0;
        if (counts.Values.Sum() < 5) { if (parent != 0) effective[ending] = parent; continue; }
        var best = counts.MaxBy(c => c.Value).Key;
        effective[ending] = best;
        if (best != parent) model[ending] = best;
    }
    return model;
}

static int Predict(Dictionary<string, byte> model, string key)
{
    for (var length = Math.Min(SuffixStressModel.MaxSuffix, key.Length - 1); length >= 1; length--)
        if (model.TryGetValue(key[^length..], out var fromEnd))
        {
            var index = VowelIndexFromEnd(key, fromEnd);
            if (index >= 0) return index;
            break;
        }
    return StressPredictor.Predict(key);
}

static int VowelIndexFromEnd(string key, int fromEnd)
{
    var seen = 0;
    for (var i = key.Length - 1; i >= 0; i--)
        if (RussianLetters.IsVowel(key[i]) && ++seen == fromEnd) return i;
    return -1;
}

if (reportPath is not null)
{
    using var report = new StreamWriter(reportPath, false, new UTF8Encoding(false));
    foreach (var (key, readings) in counts.OrderBy(k => k.Key, StringComparer.Ordinal))
        report.WriteLine(key + "\t" + string.Join(" ", readings.OrderByDescending(r => r.Value)
            .Select(r => $"{Mark(key, r.Key)}:{r.Value}")));
}

static string Mark(string key, StressVariant reading)
{
    var letters = reading.Yo ? key[..reading.Stress] + 'ё' + key[(reading.Stress + 1)..] : key;
    return RussianLetters.Mark(letters, reading.Stress);
}

string sha256;
using (var dump = File.OpenRead(dumpPath))
    sha256 = Convert.ToHexStringLower(SHA256.HashData(dump));
var manifest = new JsonObject
{
    ["file"] = Path.GetFileName(outPath),
    ["format"] = "TiSpeech.Russian CompactStressDictionary v1",
    ["forms"] = dictionary.Count,
    ["homographs"] = homographs,
    ["nounForms"] = nounsPath is null ? null : nouns.Count,
    ["nounFile"] = nounsPath is null ? null : Path.GetFileName(nounsPath),
    ["nounHomographs"] = nounsPath is null ? null : nounHomographs.Count,
    ["bytes"] = new FileInfo(outPath).Length,
    ["source"] = new JsonObject
    {
        ["name"] = "English Wiktionary, Russian entries, via wiktextract (kaikki.org)",
        ["url"] = sourceUrl ?? "https://kaikki.org/dictionary/Russian/kaikki.org-dictionary-Russian.jsonl.gz",
        ["file"] = Path.GetFileName(dumpPath),
        ["sha256"] = sha256,
        ["retrieved"] = File.GetLastWriteTimeUtc(dumpPath).ToString("yyyy-MM-dd"),
        ["entries"] = entries,
    },
    ["license"] = "CC BY-SA 4.0 and GFDL (Wiktionary content); the dictionary file is an adaptation under CC BY-SA 4.0",
    ["attribution"] = "Wiktionary contributors, https://en.wiktionary.org/; extraction by wiktextract (Tatu Ylonen)",
    ["tool"] = "TiSpeech.Russian/tools/BuildStressDict",
};
var manifestPath = Path.ChangeExtension(outPath, ".manifest.json");
File.WriteAllText(manifestPath, manifest.ToJsonString(new JsonSerializerOptions { WriteIndented = true, Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping }) + "\n");

Console.WriteLine($"{entries} Russian entries → {dictionary.Count} forms ({homographs} homographs), " +
                  $"{new FileInfo(outPath).Length / 1024} KiB; skipped {skippedChars} non-Russian, {skippedUnmarked} unmarked");
return 0;
