// singer-tests: the singing model without JUCE or a DAW (docs/ARCHITECTURE.md,
// section 7): phoneme parsing, syllables in three languages, the parts the
// renderer finds, the pitch of a held note, a seamless loop, the release.
//
//   singer-tests [OUT_DIR]   writes held-note WAVs to OUT_DIR when given

#include "singer/Lyrics.h"
#include "singer/RussianText.h"
#include "singer/Phonemes.h"
#include "singer/SyllableRenderer.h"
#include "singer/Voice.h"

#include <tispeech/capi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace
{
int failures = 0, checks = 0;

void check (bool ok, const std::string& what)
{
    ++checks;
    if (! ok)
    {
        ++failures;
        std::printf ("FAIL: %s\n", what.c_str());
    }
}

void checkEqual (const std::string& got, const std::string& expected, const std::string& what)
{
    check (got == expected, what + ": got \"" + got + "\", expected \"" + expected + "\"");
}

/** Syllables of a phoneme line: "-" between syllables, " " between words. */
std::string split (const std::string& line, singer::SyllableRules rules)
{
    const auto lyrics = singer::buildLyrics ({ line }, rules);
    std::string out;
    for (const auto& s : lyrics.syllables)
    {
        if (! out.empty())
            out += s.startsWord ? " " : "-";
        out += s.phonemes;
    }
    return out;
}

void testPhonemes()
{
    using singer::Phoneme;
    const auto shh = singer::parsePhonemeWord ("SHH");
    check (shh && *shh == std::vector<Phoneme> { { "S", 0 }, { "HH", 0 } }, "SHH reads S + HH");
    const auto mama = singer::parsePhonemeWord ("MAA5MAX");
    check (mama && *mama == std::vector<Phoneme> { { "M", 0 }, { "AA", '5' }, { "M", 0 }, { "AX", 0 } }, "MAA5MAX");
    const auto hello = singer::parsePhonemeWord ("/HAE5PIY");
    check (hello && hello->size() == 4 && (*hello)[0].name == "/H", "/HAE5PIY starts with /H");
    check (! singer::parsePhonemeWord ("XAA"), "X is not a phoneme");
    check (! singer::parsePhonemeWord ("5AA"), "a stress digit needs a phoneme before it");
}

void testSyllables()
{
    using R = singer::SyllableRules;
    // Russian, as the RuVoice front end writes it.
    checkEqual (split (" MAA5MAX MIH5LAX RAA5MUW.", R::Russian), "MAA5-MAX MIH5-LAX RAA5-MUW", "мама мыла раму");
    checkEqual (split (" KAA5RTAX, PAHLXKAA5, NAHYTIY5.", R::Russian), "KAA5RX-TAX PAHLX-KAA5 NAHY-TIY5",
                "a sonorant before a consonant closes the syllable");
    checkEqual (split (" DAO5LYAX, SEH5RTSAX, SIHMYAA5.", R::Russian), "DAO5-LYAX SEH5RX-TSAX SIH-MYAA5",
                "a consonant before Y stays with it");
    checkEqual (split (" YAA5 PAHYUW5 PAH RUW5SKIH, ZDRAA5STVUWYTIH, VZGLYAA5T.", R::Russian),
                "YAA5 PAH-YUW5 PAH RUW5-SKIH ZDRAA5-STVUWY-TIH VZGLYAA5T", "я пою по-русски, здравствуйте, взгляд");
    checkEqual (split (" V LIHSUW5 RAXDIHLAA5S YAO5LAXCHKAX", R::Russian), "VLIH-SUW5 RAX-DIH-LAA5S YAO5-LAX-CHKAX",
                "a word without a vowel joins the next");
    checkEqual (split (" AA5 V.", R::Russian), "AA5V", "a word without a vowel at the end joins the one before");
    checkEqual (split (" LXAA5", R::Russian), "LAA5", "LX at a syllable's start is L");

    // English, as the engine's front end writes it.
    checkEqual (split (" TWIH5NXKUL TWIH5NXKUL LIH5TUL STAA4R,", R::English),
                "TWIH5NX-KUL TWIH5NX-KUL LIH5-TUL STAA4RX", "twinkle twinkle little star");
    checkEqual (split (" /HAE5PIY BER5THDEY1 TUW YUW5.", R::English), "/HAE5-PIY BER5TH-DEY1 TUW YUW5", "happy birthday");
    checkEqual (split (" WAH5NDER SIH5NXGIHNX STREH5NXTH", R::English), "WAH5N-DER SIH5NX-GIHNX STREH5NXTH",
                "the longest English onset");
    checkEqual (split (" EH5KSTRAX AX5SKT", R::English), "EH5K-STRAX AX5SKT", "S + stop + R starts a syllable");

    // Spanish, as the engine's front end writes it.
    checkEqual (split (" PROHBLEH5MAA, KOHNSTRUWIY5R, PEH5RROH, NIY5NYOH", R::Spanish),
                "PROH-BLEH5-MAA KOHNS-TRUW-IY5RX PEH5RX-ROH NIY5-NYOH", "problema, construir, perro, niño");

    const auto lyrics = singer::buildLyrics ({ " LAA5 LAA5.", "", " MAA5MAX XQ." }, R::Russian);
    check (lyrics.syllables.size() == 4, "two lines, four syllables");
    check (lyrics.lineStarts == std::vector<int> { 0, 2 }, "an empty line is no line");
    check (lyrics.syllables[3].line == 1, "line numbers");
    check (lyrics.problems == std::vector<std::string> { "XQ" }, "an unreadable word is reported");
}

double centsOff (const std::vector<float>& x, int from, int to, double rate, double hz)
{
    const double period = singer::measurePeriod (x.data(), from, to, rate / hz);
    return period > 0.0 ? 1200.0 * std::log2 ((rate / period) / hz) : 9999.0;
}

std::string shownLyrics (const singer::Lyrics& lyrics)
{
    std::string out;
    for (size_t i = 0; i < lyrics.syllables.size(); ++i)
        out += (i == 0 ? "" : lyrics.syllables[i].startsWord ? " " : "-") + lyrics.syllables[i].display;
    return out;
}

void testRussianText()
{
    using singer::splitSpelling;
    const auto join = [] (const std::vector<std::string>& parts) {
        std::string out;
        for (const auto& p : parts) out += (out.empty() ? "" : "-") + p;
        return out;
    };
    checkEqual (join (splitSpelling ("к+арта", 2)), "ка\u0301р-та", "a sonorant before a consonant closes the syllable");
    checkEqual (join (splitSpelling ("ч+айник", 2)), "ча\u0301й-ник", "й closes it too");
    checkEqual (join (splitSpelling ("больш+ой", 2)), "боль-шо\u0301й", "ь stays with its consonant");
    checkEqual (join (splitSpelling ("семь+я", 2)), "се-мья\u0301", "one consonant and ь start the next syllable");
    checkEqual (join (splitSpelling ("+ёлочка", 3)), "ё-ло-чка", "ё shows its own stress");
    checkEqual (join (splitSpelling ("д+ом", 1)), "дом", "one syllable, no accent");
    check (splitSpelling ("д+ом", 2).empty(), "vowels that do not match the syllables give nothing");

    const auto lyrics = singer::buildLyrics (
        { { { "V", "в" }, { "LIHSUW5", "лес+у" }, { "RAXDIHLAA5S", "родил+ась" } },
          { { "/HEH5LOW", "" }, { "S", "с" } } },
        singer::SyllableRules::Russian);
    checkEqual (shownLyrics (lyrics), "в ле-су\u0301 ро-ди-ла\u0301сь /heh-low с",
                "letters by syllable; в joins the next word, с the word before");
    check (lyrics.syllables[0].phonemes == "VLIH" && lyrics.syllables.back().phonemes == "LOWS",
           "the joined words are sung with their neighbours");
    check (lyrics.lineStarts == std::vector<int> { 0, 5 }, "two lines");

    const auto read = singer::readRussian ({ "Мама мыла раму.", "", "21 января" });
    check (read.problems.empty() && read.lines.size() == 3, "three lines read");
    checkEqual (shownLyrics (singer::buildLyrics (read.lines, singer::SyllableRules::Russian)),
                "ма\u0301-ма мы\u0301-ла ра\u0301-му два\u0301-дцать пе\u0301р-во-е ян-ва-ря\u0301",
                "Russian text to syllables (a date alone is nominative)");
    checkEqual (read.phonemeLines.at (0), "MAA5MAX MIH5LAX RAA5MUW.", "the whole line's phonemes, as rusay prints them");
}

void writeWav (const std::string& path, const std::vector<float>& samples, int rate)
{
    std::ofstream out (path, std::ios::binary);
    const auto put32 = [&out] (uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); };
    const auto put16 = [&out] (uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); };
    const auto bytes = (uint32_t) (samples.size() * 2);
    out.write ("RIFF", 4); put32 (36 + bytes); out.write ("WAVEfmt ", 8);
    put32 (16); put16 (1); put16 (1); put32 ((uint32_t) rate); put32 ((uint32_t) rate * 2); put16 (2); put16 (16);
    out.write ("data", 4); put32 (bytes);
    for (const auto s : samples)
        put16 ((uint16_t) (int16_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f));
}

void testHeldNotes (const char* outDir)
{
    constexpr int rate = 48000;
    const struct { const char* phonemes; int voice; int note; } cases[] = {
        { "LAA5", 0, 48 }, { "LAA5", 0, 57 }, { "LAA5", 1, 69 }, { "MIY5", 1, 72 }, { "NOW5", 5, 55 },
        { "SAY5", 6, 76 }, { "RUW5", 19, 67 }, { "TAX", 3, 74 }, { "PAHLX", 4, 50 }, { "KAA5RX", 0, 60 },
        { "VLIH", 13, 64 }, { "MEH5N", 11, 45 },
    };
    for (const auto& c : cases)
    {
        const auto name = std::string (c.phonemes) + " voice " + std::to_string (c.voice) + " note " + std::to_string (c.note);
        const double hz = 440.0 * std::pow (2.0, (c.note - 69) / 12.0);
        singer::Voice voice;
        voice.prepare (rate, 5.0);
        singer::VoiceSettings settings;
        settings.personality = c.voice;
        settings.f0Perturb = 0;
        const auto rc = singer::renderSyllable (TISPEECH_LANG_ENGLISH, c.phonemes, settings, hz, true, true, voice.syllable());
        check (rc == TISPEECH_OK, name + ": renders");
        const auto& s = voice.syllable();
        check (s.nucleusStart > s.start && s.nucleusEnd > s.nucleusStart, name + ": nucleus found after the start");
        check (s.start < s.nucleusStart - 100 || s.nucleusStart < 400, name + ": the leading silence is skipped");
        if (std::getenv ("SINGER_VERBOSE") != nullptr)
            std::printf ("%s: start %d nucleus %d..%d end %d diph %d period %.3f (expected %.3f) corr %.4f loop %.1f+%.1f\n",
                         name.c_str(), s.start, s.nucleusStart, s.nucleusEnd, s.end, (int) s.diphthong, s.period,
                         singer::engineRate / std::clamp (std::lround (hz), 10L, 2000L), s.pitchCorrection, s.loopStart, s.loopLength);
        check (s.hasLoop(), name + ": has a loop");
        if (! s.hasLoop())
            continue;

        // Hold 1.5 s, release, render 1.5 s more.
        std::vector<float> out ((size_t) rate * 3, 0.0f);
        voice.start (1.0f, true);
        const int block = 480;
        for (int at = 0; at < (int) out.size(); at += block)
        {
            if (at == rate * 3 / 2)
                voice.release();
            voice.render (out.data() + at, block, 1.0);
        }
        if (outDir != nullptr)
            writeWav (std::string (outDir) + "/" + c.phonemes + "-v" + std::to_string (c.voice) + "-n" + std::to_string (c.note) + ".wav", out, rate);

        // The held part is on pitch, early and late (the loop does not drift).
        const double early = centsOff (out, rate / 2, rate / 2 + rate / 4, rate, hz);
        const double late = centsOff (out, rate * 5 / 4, rate * 3 / 2, rate, hz);
        check (std::abs (early) <= 5.0 && std::abs (late) <= 5.0,
               name + ": on pitch, " + std::to_string (early) + " and " + std::to_string (late) + " cents");

        // Seamless: the held part has no jump bigger than any in the engine's own vowel.
        float ownJump = 0.0f;
        for (int i = s.nucleusStart + 1; i < s.nucleusEnd; ++i)
            ownJump = std::max (ownJump, std::abs (s.samples[(size_t) i] - s.samples[(size_t) i - 1]));
        float heldJump = 0.0f;
        for (int i = rate / 2; i < rate * 3 / 2; ++i)
            heldJump = std::max (heldJump, std::abs (out[(size_t) i] - out[(size_t) i - 1]));
        // At 48 kHz each engine step is spread over ~4.35 output samples.
        check (heldJump <= ownJump / 4.35f * 1.5f + 0.01f,
               name + ": seamless loop (jump " + std::to_string (heldJump) + " vs " + std::to_string (ownJump / 4.35f) + ")");

        // Sounding all the way through the hold, silent soon after the release.
        float quietest = 1.0f;
        for (int w = rate / 4; w + rate / 20 <= rate * 3 / 2; w += rate / 20)
        {
            float peak = 0.0f;
            for (int i = w; i < w + rate / 20; ++i)
                peak = std::max (peak, std::abs (out[(size_t) i]));
            quietest = std::min (quietest, peak);
        }
        check (quietest > 0.02f, name + ": sounds while held (quietest 50 ms peak " + std::to_string (quietest) + ")");
        float tail = 0.0f;
        for (size_t i = (size_t) (rate * 2.2); i < out.size(); ++i)
            tail = std::max (tail, std::abs (out[i]));
        check (tail == 0.0f && ! voice.isActive(), name + ": ends within 0.7 s of the release");
    }
}

void testShortNoteAndLegato()
{
    constexpr int rate = 44100;
    singer::VoiceSettings settings;
    singer::Voice voice;
    voice.prepare (rate, 5.0);
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "MAA5", settings, 220.0, true, true, voice.syllable());
    const auto spoken = (double) (voice.syllable().end - voice.syllable().start) / singer::engineRate;

    // Released at once: the syllable plays no longer than spoken, the vowel cut to its end.
    std::vector<float> out ((size_t) rate * 2, 0.0f);
    voice.start (1.0f, true);
    voice.release();
    int at = 0;
    while (voice.isActive() && at < (int) out.size())
    {
        voice.render (out.data() + at, 64, 1.0);
        at += 64;
    }
    const double played = (double) at / rate * (220.0 * voice.syllable().period / singer::engineRate);
    check (played < spoken && played > spoken - (double) (voice.syllable().nucleusEnd - voice.syllable().nucleusStart) / singer::engineRate,
           "a short note plays the syllable, shortened, " + std::to_string (played) + " of " + std::to_string (spoken) + " s");

    // Legato: the held syllable skips to its end and is gone within 0.12 s.
    voice.syllable().samples.clear();
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "MEH5N", settings, 220.0, true, true, voice.syllable());
    voice.start (1.0f, true);
    std::vector<float> scratch ((size_t) rate, 0.0f);
    voice.render (scratch.data(), rate / 2, 1.0);
    check (voice.isHeld(), "held after 0.5 s");
    voice.finishQuickly();
    voice.render (scratch.data(), (int) (rate * 0.125), 1.0);
    check (! voice.isActive(), "gone 0.125 s after finishQuickly");

    // No vowel: no loop, played once.
    voice.syllable().samples.clear();
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "ST", settings, 220.0, true, true, voice.syllable());
    check (voice.syllable().nucleusStart < 0 && ! voice.syllable().hasLoop(), "ST has no nucleus and no loop");
}
} // namespace

int main (int argc, char* argv[])
{
    const char* outDir = argc > 1 ? argv[1] : nullptr;
    testPhonemes();
    testSyllables();
    testRussianText();
    testHeldNotes (outDir);
    testShortNoteAndLegato();
    std::printf ("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
