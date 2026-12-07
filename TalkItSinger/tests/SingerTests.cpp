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
    else if (std::getenv ("SINGER_VERBOSE") != nullptr)
    {
        std::printf ("ok: %s\n", what.c_str());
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

/** Plays the voice for `seconds` with `e`. */
std::vector<float> play (singer::Voice& voice, double seconds, const singer::Expression& e, int rate)
{
    std::vector<float> out ((size_t) (seconds * rate), 0.0f);
    for (size_t at = 0; at < out.size(); at += 64)
        voice.render (out.data() + at, (int) std::min<size_t> (64, out.size() - at), e);
    return out;
}

double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to && i < x.size(); ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / (double) std::max<size_t> (1, to - from));
}

void testExpression()
{
    constexpr int rate = 44100;
    singer::VoiceSettings settings;
    singer::Voice voice;
    voice.prepare (rate, 5.0);
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "MAA5", settings, 220.0, true, true, voice.syllable());
    check (voice.syllable().open, "MAA5 is an open syllable");

    // Vibrato: 50 cents at 5 Hz swings the pitch about ±50 cents.
    singer::Expression e;
    e.vibratoCents = 50.0;
    e.vibratoHz = 5.0;
    e.vibratoDelay = 0.0;
    voice.start (singer::Articulation {});
    auto out = play (voice, 1.5, e, rate);
    double low = 1e9, high = -1e9;
    for (int at = rate / 2; at + 1764 < (int) out.size(); at += 441)
    {
        const double c = centsOff (out, at, at + 1764, rate, 220.0);
        low = std::min (low, c);
        high = std::max (high, c);
    }
    check (high > 30.0 && high < 70.0 && low < -30.0 && low > -70.0,
           "vibrato swings " + std::to_string ((int) low) + ".." + std::to_string ((int) high) + " cents");

    // Glide: from an octave up to the note over 0.6 s.
    singer::Articulation glide;
    glide.glideSemitones = 12.0;
    glide.glideSeconds = 0.6;
    voice.start (glide);
    out = play (voice, 1.2, singer::Expression {}, rate);
    const double halfway = centsOff (out, (int) (0.28 * rate), (int) (0.32 * rate), rate, 220.0 * std::exp2 (0.5));
    const double after = centsOff (out, (int) (0.9 * rate), (int) (0.95 * rate), rate, 220.0);
    check (std::abs (halfway) < 150.0, "halfway through the glide, half an octave up (" + std::to_string ((int) halfway) + " ct)");
    check (std::abs (after) < 10.0, "after the glide, on the note (" + std::to_string ((int) after) + " ct)");

    // Ring-out: an open syllable released with 0.4 s keeps its vowel as it fades.
    voice.start (singer::Articulation {});
    play (voice, 0.5, singer::Expression {}, rate);
    const auto before = play (voice, 0.05, singer::Expression {}, rate);
    voice.release (0.4);
    out = play (voice, 0.5, singer::Expression {}, rate);
    check (rms (out, (size_t) (0.15 * rate), (size_t) (0.2 * rate)) > 0.3 * rms (before, 0, before.size()),
           "0.15 s after release the vowel still sounds");
    check (! voice.isActive(), "gone after the 0.4 s ring-out");

    singer::RenderedSyllable closed;
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "MAA5N", settings, 220.0, true, true, closed);
    check (! closed.open, "MAA5N is closed");

    // Character: the sinc kernel leaves far fewer images above the engine's band than linear, linear fewer than hold.
    const auto roughness = [&] (singer::Interpolation how) {
        singer::Expression x;
        x.interpolation = how;
        voice.start (singer::Articulation {});
        const auto y = play (voice, 0.6, x, rate);
        double high = 0.0, all = 0.0;
        for (size_t i = (size_t) (0.3 * rate); i < y.size(); ++i)
        {
            const double d = y[i] - 2.0 * y[i - 1] + y[i - 2];
            high += d * d;
            all += (double) y[i] * y[i];
        }
        return high / all;
    };
    const double hold = roughness (singer::Interpolation::Hold), linear = roughness (singer::Interpolation::Linear),
                 sinc = roughness (singer::Interpolation::Sinc);
    check (sinc < 0.5 * linear && linear < hold,
           "high-frequency energy: hold " + std::to_string (hold) + " > linear " + std::to_string (linear) + " > sinc "
               + std::to_string (sinc));

    // A vowel too short to loop (unstressed, fast consonants) is rendered again so it holds, in tune.
    singer::VoiceSettings fast;
    fast.personality = 9;
    fast.rate = 320;
    fast.f0Perturb = 0;
    singer::RenderedSyllable shortVowel;
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "CHKAX", fast, 659.26, true, true, shortVowel);
    check (! shortVowel.hasLoop(), "CHKAX at rate 320: too short to loop as it is");
    singer::renderSungSyllable (TISPEECH_LANG_ENGLISH, "CHKAX", fast, 659.26, voice.syllable());
    check (voice.syllable().hasLoop(), "renderSungSyllable makes it loop");
    voice.start (singer::Articulation {});
    out = play (voice, 0.8, singer::Expression {}, rate);
    const double held = centsOff (out, (int) (0.5 * rate), (int) (0.7 * rate), rate, 659.26);
    check (voice.isHeld() && std::abs (held) < 10.0, "and hold in tune (" + std::to_string ((int) held) + " ct)");

    // Whisper: no pitch to correct, still a loop.
    singer::VoiceSettings whisper;
    whisper.voicing = 2;
    singer::RenderedSyllable whispered;
    singer::renderSyllable (TISPEECH_LANG_ENGLISH, "MAA5", whisper, 220.0, true, true, whispered);
    check (whispered.hasLoop() && whispered.pitchCorrection == 1.0, "a whisper loops, uncorrected");
}

int main (int argc, char* argv[])
{
    const char* outDir = argc > 1 ? argv[1] : nullptr;
    testPhonemes();
    testSyllables();
    testRussianText();
    testHeldNotes (outDir);
    testShortNoteAndLegato();
    testExpression();
    std::printf ("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
