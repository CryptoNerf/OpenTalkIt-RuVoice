using TiSpeech;
using TiSpeech.Russian;
using TiSpeech.Russian.SoftVoice;

// rusay [-s] [-g] [-y NAME] [-a NAME] [-v VOICE] [-p PITCH] [-r RATE] [-m natural|monotone|sung]
//       [-w normal|breathy|whispered] "Русский текст" out.wav
//   -s  Spanish carrier instead of English (-e, the default, is still accepted)
//   -y  vowel name for ы (default IH; try IX, UH)
//   -a  vowel name for the first pre-stress а/о, [ɐ] (default AH; try AA)
//   -g  soft consonants with no vowel after them get a glide (мать → M AA T Y)
//   -v  personality 0..19 (TiPersonality), default 0
const string usage =
    "usage: rusay [-s] [-g] [-y NAME] [-a NAME] [-v VOICE] [-p PITCH] [-r RATE] [-m natural|monotone|sung] " +
    "[-w normal|breathy|whispered] \"текст\" out.wav";

var english = true;
var overrides = new Dictionary<TiSpeech.Russian.Phonetics.RuPhone, string>();
var glide = false;
var voice = TiPersonality.Male;
int pitch = -1, rate = -1, f0 = -1, voicing = -1;
var rest = new List<string>();
for (var i = 0; i < args.Length; i++)
{
    switch (args[i])
    {
        case "-e": english = true; break;
        case "-s": english = false; break;
        case "-y": overrides[TiSpeech.Russian.Phonetics.RuPhone.Y] = args[++i]; break;
        case "-a": overrides[TiSpeech.Russian.Phonetics.RuPhone.Ah] = args[++i]; break;
        case "-g": glide = true; break;
        case "-v": voice = (TiPersonality)ushort.Parse(args[++i]); break;
        case "-p": pitch = int.Parse(args[++i]); break;
        case "-r": rate = int.Parse(args[++i]); break;
        case "-m": f0 = (int)Enum.Parse<TiF0Style>(args[++i], ignoreCase: true); break;
        case "-w": voicing = (int)Enum.Parse<TiVoicingMode>(args[++i], ignoreCase: true); break;
        default: rest.Add(args[i]); break;
    }
}
if (rest.Count != 2)
{
    Console.Error.WriteLine(usage);
    return 2;
}

var style = glide ? PalatalizationStyle.Glide : PalatalizationStyle.Plain;
CarrierProfileBase carrier = english
    ? new EnglishCarrierProfile(style) { VowelOverrides = overrides }
    : new SpanishCarrierProfile(style) { VowelOverrides = overrides };
var frontEnd = RussianFrontEnd.CreateDefault(carrier);
var analysis = frontEnd.Analyze(rest[0]);
var phonemes = analysis.ToPhonemes(wordMarks: false);

Console.WriteLine($"stress:   {analysis.StressedText}");
Console.WriteLine($"ipa:      {analysis.Ipa}");
Console.WriteLine($"phonemes: {phonemes}  ({carrier.Name} carrier)");
foreach (var warning in analysis.Warnings) Console.WriteLine($"warning:  {warning}");

if (!TiSpeechNative.IsAvailable)
{
    Console.Error.WriteLine(TiSpeechNative.UnavailableReason);
    return 1;
}
var audio = TiSpeechNative.Synthesize(carrier.Carrier, phonemes,
    new TiVoiceOptions(voice, pitch, rate, voicing, f0));
if (!audio.IsSuccess)
{
    Console.Error.WriteLine($"rusay: synthesis failed: {audio.Status} {audio.Message}");
    return 1;
}
using (var file = File.Create(rest[1]))
    PcmWaveFile.Write(file, audio.Samples!, audio.SampleRate);
Console.WriteLine($"wrote {audio.Samples!.Length} samples at {audio.SampleRate} Hz to {rest[1]}");
return 0;
