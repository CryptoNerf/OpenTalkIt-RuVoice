using System.Text;
using TiSpeech;
using TiSpeech.Russian;

// dumpgolden CORPUS OUT
//   For each line of CORPUS (UTF-8, one text per line) writes
//   text TAB phonemes TAB phonemes with word marks TAB stressed text TAB warnings joined by " | ",
//   or text TAB !FAIL where TextToPhonemes would fail. Latin words need the native library.
if (args.Length != 2)
{
    Console.Error.WriteLine("usage: dumpgolden CORPUS OUT");
    return 2;
}
if (!TiSpeechNative.IsAvailable)
    Console.Error.WriteLine($"warning: no native library, Latin words are skipped: {TiSpeechNative.UnavailableReason}");

var frontEnd = RussianFrontEnd.CreateDefault();
var utf8 = new UTF8Encoding(false);
var lines = File.ReadAllText(args[0], utf8).Split('\n');
using var writer = new StreamWriter(args[1], false, utf8) { NewLine = "\n" };
var watch = System.Diagnostics.Stopwatch.StartNew();
var count = 0;
foreach (var line in lines)
{
    if (line.Length == 0 && count == lines.Length - 1) break; // the file's last newline
    count++;
    try
    {
        var analysis = frontEnd.Analyze(line);
        writer.WriteLine($"{line}\t{analysis.ToPhonemes(false)}\t{analysis.ToPhonemes(true)}\t" +
                         $"{analysis.StressedText}\t{string.Join(" | ", analysis.Warnings)}");
    }
    catch (Exception ex) when (ex is InvalidOperationException or ArgumentException or FormatException)
    {
        writer.WriteLine($"{line}\t!FAIL");
    }
    catch (Exception ex)
    {
        writer.WriteLine($"{line}\t!CRASH {ex.GetType().Name}");
    }
}
Console.WriteLine($"{count} lines in {watch.ElapsedMilliseconds} ms");
return 0;
