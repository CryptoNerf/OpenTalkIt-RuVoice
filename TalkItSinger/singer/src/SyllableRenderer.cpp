#include "singer/SyllableRenderer.h"
#include "singer/Phonemes.h"

#include <tispeech/capi.h>

#include <algorithm>
#include <cmath>

namespace singer
{
namespace
{
constexpr int frame = 91;            // the engine's parameter frame, in samples
constexpr int f0Monotone = 2, f0Natural = 0;

bool isDiphthongCode (int code)
{
    // EY AY OY AW OW, and the vowels merged with R, glide from one quality to
    // another: they are held near their start.
    return (code >= 31 && code <= 40) || (code >= 43 && code <= 52);
}

double correlation (const float* x, int a, int b, int length)
{
    double xy = 0.0, xx = 0.0, yy = 0.0;
    for (int k = 0; k < length; ++k)
    {
        xy += (double) x[a + k] * x[b + k];
        xx += (double) x[a + k] * x[a + k];
        yy += (double) x[b + k] * x[b + k];
    }
    return xx > 0.0 && yy > 0.0 ? xy / std::sqrt (xx * yy) : 0.0;
}
} // namespace

namespace
{
/** The lag in [lo, hi] where x matches itself best, refined between samples; 0 if none matches well. */
double bestLag (const float* x, int from, int window, int lo, int hi)
{
    int best = -1;
    double bestValue = -2.0;
    for (int lag = lo; lag <= hi; ++lag)
    {
        const double c = correlation (x, from, from + lag, window);
        if (c > bestValue)
        {
            bestValue = c;
            best = lag;
        }
    }
    if (best < 0 || bestValue < 0.5)
        return 0.0;
    if (best == lo || best == hi)
        return best;
    const double a = correlation (x, from, from + best - 1, window);
    const double c = correlation (x, from, from + best + 1, window);
    const double denominator = a - 2.0 * bestValue + c;
    const double shift = denominator != 0.0 ? 0.5 * (a - c) / denominator : 0.0;
    return best + std::clamp (shift, -0.5, 0.5);
}
} // namespace

double measurePeriod (const float* x, int from, int to, double expected)
{
    const int span = to - from;
    if (expected < 2.0 || span < (int) (3.0 * expected))
        return 0.0;
    // Coarse: a few periods apart, where a 5 % search cannot reach the next multiple.
    const int m1 = std::clamp ((int) ((span / 2) / expected), 1, 4);
    int lo = std::max (1, (int) std::floor (m1 * expected * 0.95));
    int hi = (int) std::ceil (m1 * expected * 1.05);
    if (span - hi - 2 < (int) expected)
        return 0.0;
    const double coarse = bestLag (x, from, span - hi - 2, lo, hi) / m1;
    if (coarse <= 0.0)
        return 0.0;
    // Fine: half the range apart, searching only near that many coarse periods,
    // so the lag of best match divided by m is m times more precise.
    const int m = std::max (1, (int) ((span / 2) / coarse));
    lo = std::max (1, (int) std::floor ((m - 0.3) * coarse));
    hi = (int) std::ceil ((m + 0.3) * coarse);
    if (span - hi - 2 < (int) coarse)
        return coarse;
    const double fine = bestLag (x, from, span - hi - 2, lo, hi) / m;
    // Far apart, the two windows may hold a vowel still changing its colour
    // (a short vowel after L at a fast rate), which pulls the lag: then the
    // fine period disagrees with the coarse one by more than the coarse one's
    // own error, half a sample over m1 periods, and the coarse one is kept.
    if (fine <= 0.0 || std::abs (fine - coarse) * m1 > 0.5)
        return coarse;
    return fine;
}

int32_t renderSyllable (uint32_t language, const std::string& phonemes, const VoiceSettings& voice,
                        double hz, bool monotone, bool findLoop, RenderedSyllable& out)
{
    out.start = out.end = 0;
    out.nucleusStart = out.nucleusEnd = -1;
    out.diphthong = false;
    out.open = false;
    out.period = out.loopStart = out.loopLength = out.crossfade = 0.0;
    out.pitchCorrection = 1.0;
    out.samples.clear();

    // hz <= 0: the voice's own pitch, as Talk It! speaks.
    const int pitch = hz <= 0.0 ? -1 : (int) std::clamp (std::lround (hz), 10L, 2000L);
    const tispeech_voice_options options { std::clamp (voice.personality, 0, 19), pitch, voice.rate, voice.voicing,
                                           monotone ? f0Monotone : f0Natural, -1, voice.f0Perturb,
                                           voice.vowelFactor, voice.glottalSource };
    uint8_t* pcm = nullptr;
    int32_t count = 0, rate = 0;
    tispeech_event* events = nullptr;
    int32_t eventCount = 0;
    const auto rc = tispeech_synthesize_events (language, phonemes.c_str(), &options, TISPEECH_EVENTS_PHONEME,
                                                &pcm, &count, &rate, &events, &eventCount);
    if (rc != TISPEECH_OK)
        return rc;

    // The engine pads its last buffer with silence (0x80).
    int end = count;
    while (end > 0 && std::abs ((int) pcm[end - 1] - 0x80) <= 1)
        --end;
    int firstSound = 0;
    while (firstSound < end && std::abs ((int) pcm[firstSound] - 0x80) <= 1)
        ++firstSound;

    out.samples.resize ((size_t) end);
    for (int i = 0; i < end; ++i)
        out.samples[(size_t) i] = (float) ((int) pcm[i] - 0x80) / 128.0f;
    tispeech_free_samples (pcm);
    out.end = end;

    // Phoneme events: the first one marks where speech begins (the noise of a
    // consonant may start a frame or two before it); a nucleus code marks the
    // vowel, and the event after it the vowel's end.
    int firstEvent = -1;
    for (int i = 0; i < eventCount; ++i)
    {
        const auto& e = events[i];
        if (e.code != TISPEECH_EVENT_PHONEME || e.sample >= end)
            continue;
        if (firstEvent < 0)
            firstEvent = e.sample;
        if (out.nucleusStart < 0 && isNucleusCode (e.value))
        {
            out.nucleusStart = e.sample;
            out.diphthong = isDiphthongCode (e.value);
            out.nucleusEnd = end;
            out.open = true;
            bool first = true;
            for (int j = i + 1; j < eventCount; ++j)
                if (events[j].code == TISPEECH_EVENT_PHONEME)
                {
                    if (first)
                        out.nucleusEnd = std::min (end, (int) events[j].sample);
                    first = false;
                    // Silence (27) and pauses (4) are not a coda.
                    if (events[j].value != 27 && events[j].value != 4)
                        out.open = false;
                }
        }
    }
    tispeech_free_events (events);
    out.start = std::clamp (std::min (firstSound, firstEvent < 0 ? firstSound : firstEvent - 3 * frame), 0, end);

    if (! findLoop || pitch < 0 || out.nucleusStart < 0 || out.nucleusEnd <= out.nucleusStart)
        return TISPEECH_OK;

    const double length = out.nucleusEnd - out.nucleusStart;
    const double expected = engineRate / pitch;
    // Measure where the vowel is steady, then loop there.
    const double from = out.nucleusStart + length * (out.diphthong ? 0.10 : 0.25);
    const double to = out.nucleusStart + length * (out.diphthong ? 0.45 : 0.85);
    // A whisper has no pitch; whatever period the search found would be noise.
    out.period = voice.voicing == 2 ? 0.0 : measurePeriod (out.samples.data(), (int) from, (int) to, expected);
    if (out.period <= 0.0)
    {
        // No clear period (a whispered or breathy voice): loop the middle as
        // it is, with a longer crossfade, and leave the pitch as rendered. A
        // whisper has no pitch a short loop could spoil; a voice does, so it
        // needs a longer middle (renderSungSyllable renders it again longer).
        out.crossfade = std::min (220.0, (to - from) / 4.0);
        if (to - from - out.crossfade >= (voice.voicing == 2 ? 2.0 : 4.0) * out.crossfade)
        {
            out.loopStart = from;
            out.loopLength = to - from - out.crossfade;
        }
        return TISPEECH_OK;
    }
    out.pitchCorrection = hz * out.period / engineRate;

    out.crossfade = std::clamp (out.period, 48.0, 160.0);
    const double room = (to - from) - out.crossfade;
    const auto periods = std::floor (room / out.period);
    if (periods < 2.0)
        return TISPEECH_OK;
    out.loopStart = from;
    out.loopLength = periods * out.period;
    return TISPEECH_OK;
}
namespace
{
/** The phonemes with their first vowel stressed (AX as AH), or empty when it already is (or there is none). */
std::string stressFirstVowel (const std::string& phonemes)
{
    std::string out;
    bool done = false;
    size_t at = 0;
    while (at < phonemes.size())
    {
        const auto space = phonemes.find (' ', at);
        const auto token = phonemes.substr (at, space == std::string::npos ? std::string::npos : space - at);
        at = space == std::string::npos ? phonemes.size() : space + 1;
        auto parsed = parsePhonemeWord (token);
        if (! done && parsed)
            for (auto& p : *parsed)
                if (isVowel (p.name))
                {
                    if (p.stress != 0)
                        return {};
                    p.stress = '5';
                    // The schwa stays short even stressed; AH is the nearest vowel that lasts.
                    if (p.name == "AX")
                        p.name = "AH";
                    done = true;
                    break;
                }
        out += (out.empty() ? "" : " ") + (parsed ? writePhonemes (*parsed) : token);
    }
    return done ? out : std::string();
}
} // namespace

int32_t renderSungSyllable (uint32_t language, const std::string& phonemes, const VoiceSettings& voice, double hz,
                            RenderedSyllable& out)
{
    auto rc = renderSyllable (language, phonemes, voice, hz, true, true, out);
    if (rc != 0 || out.hasLoop() || out.nucleusStart < 0)
        return rc;

    // Too short to hold: stressed, a stressed vowel lasts longer, and the
    // vowel factor stretches it further (the schwa AX ignores it).
    auto longer = voice;
    longer.vowelFactor = 800;
    const auto stressed = stressFirstVowel (phonemes);
    const auto& again = stressed.empty() ? phonemes : stressed;
    rc = renderSyllable (language, again, longer, hz, true, true, out);
    if (rc != 0 || out.hasLoop() || (voice.rate >= 0 && voice.rate <= 75))
        return rc;
    longer.rate = 75; // slow: everything, the vowel too, lasts longer
    return renderSyllable (language, again, longer, hz, true, true, out);
}
} // namespace singer
