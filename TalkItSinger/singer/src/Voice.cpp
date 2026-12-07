#include "singer/Voice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace singer
{
namespace
{
constexpr double pi = 3.14159265358979323846;

/**
 * A windowed-sinc kernel for "Clean": 16 taps, 256 phases (and one more, so
 * phases interpolate), cut off at 0.45 of the engine's rate (4.96 kHz),
 * Blackman-Harris window, each phase summing to 1.
 */
struct SincTable
{
    static constexpr int taps = 16, half = taps / 2, phases = 256;
    std::array<float, (phases + 1) * taps> h {};

    SincTable()
    {
        constexpr double cutoff = 0.45;
        for (int p = 0; p <= phases; ++p)
        {
            const double frac = (double) p / phases;
            double sum = 0.0;
            for (int k = 0; k < taps; ++k)
            {
                const double t = frac - (k - half + 1); // distance from the sample at index + k - half + 1
                const double x = 2.0 * cutoff * t;
                const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
                const double w = (t + half) / taps;     // 0..1 across the window
                const double window = w <= 0.0 || w >= 1.0 ? 0.0
                    : 0.35875 - 0.48829 * std::cos (2 * pi * w) + 0.14128 * std::cos (4 * pi * w) - 0.01168 * std::cos (6 * pi * w);
                const double v = 2.0 * cutoff * sinc * window;
                h[(size_t) (p * taps + k)] = (float) v;
                sum += v;
            }
            for (int k = 0; k < taps; ++k)
                h[(size_t) (p * taps + k)] = (float) (h[(size_t) (p * taps + k)] / sum);
        }
    }
};

const SincTable& sincTable()
{
    static const SincTable table;
    return table;
}
} // namespace

void Voice::prepare (double rate, double seconds)
{
    hostRate = rate;
    sound.samples.reserve ((size_t) (engineRate * seconds));
    attackStep = (float) (1.0 / (0.002 * hostRate));
    active = false;
    sincTable(); // built here, not on the audio thread
}

void Voice::start (const Articulation& a)
{
    active = sound.end > sound.start + 1;
    holding = a.hold && sound.hasLoop();
    gain = a.gain;
    position = sound.start;
    crossfadeLeft = 0.0;
    envelope = 0.0f;
    attackStep = (float) (1.0 / (std::max (0.001, a.attackSeconds) * hostRate));
    fadeStep = 0.0f;
    tailPending = false;
    age = 0.0;
    vibratoPhase = 0.0;
    glideSemitones = a.glideSeconds > 0.0 ? a.glideSemitones : 0.0;
    glideStep = a.glideSeconds > 0.0 ? std::abs (a.glideSemitones) / (a.glideSeconds * hostRate) : 0.0;
}

void Voice::release (double ringSeconds)
{
    if (! active || ! holding)
        return;
    if (ringSeconds >= 0.0 && sound.open)
    {
        // Nothing follows the vowel: let it ring, still looping, as it fades.
        fadeStep = (float) (1.0 / (std::max (0.005, ringSeconds) * hostRate));
        return;
    }
    holding = false;
    // The vowel ends soon after the note does: skip to its last moments once
    // the nucleus has begun (now, if it has).
    tailPending = true;
}

void Voice::skipToTail (double seconds)
{
    if (sound.nucleusStart < 0 || position < sound.nucleusStart)
        return;
    const double target = sound.nucleusEnd - seconds * engineRate;
    if (target <= position + sound.crossfade)
        return;
    // In a periodic vowel, the same phase a whole number of periods later
    // sounds the same: jump there.
    jumpTo (sound.period > 0.0 ? target - std::fmod (target - position, sound.period) : target);
}

void Voice::finishQuickly (double maxSeconds)
{
    if (! active)
        return;
    holding = false;
    tailPending = false;
    if (position < sound.nucleusStart)
    {
        fadeOut (0.02); // still in the onset: there is nothing to finish
        return;
    }
    skipToTail (std::max (sound.period, 48.0) / engineRate);
    const double left = std::max (0.0, sound.end - position) / engineRate;
    fadeOut (std::clamp (left, 0.005, maxSeconds));
}

void Voice::fadeOut (double seconds)
{
    if (! active)
        return;
    holding = false;
    const auto step = (float) (1.0 / (std::max (0.001, seconds) * hostRate));
    fadeStep = fadeStep > 0.0f ? std::max (fadeStep, step) : step;
}

void Voice::jumpTo (double target)
{
    oldPosition = position;
    position = target;
    crossfadeLength = std::max (1.0, sound.crossfade > 0.0 ? sound.crossfade : 48.0);
    crossfadeLeft = crossfadeLength;
}

float Voice::read (double at) const
{
    const auto last = (double) sound.end - 1.0;
    if (at < 0.0 || at >= last)
        return 0.0f;
    const auto index = (int) at;
    const auto frac = at - (double) index;
    const float* x = sound.samples.data();
    switch (interpolation)
    {
        case Interpolation::Hold:
            return x[index];
        case Interpolation::Linear:
            return x[index] + (float) frac * (x[index + 1] - x[index]);
        case Interpolation::Sinc:
            break;
    }
    const auto& table = sincTable();
    const double phase = frac * SincTable::phases;
    const auto p = (int) phase;
    const auto mix = (float) (phase - p);
    const float* a = &table.h[(size_t) (p * SincTable::taps)];
    const float* b = a + SincTable::taps;
    const int first = index - SincTable::half + 1;
    float sum = 0.0f;
    for (int k = 0; k < SincTable::taps; ++k)
    {
        const int i = first + k;
        if (i >= 0 && i < sound.end)
            sum += x[i] * (a[k] + mix * (b[k] - a[k]));
    }
    return sum;
}

void Voice::render (float* out, int count, const Expression& e)
{
    if (! active)
        return;
    interpolation = e.interpolation;
    const double base = engineRate / hostRate * sound.pitchCorrection * e.bend;
    const double loopEnd = sound.loopStart + sound.loopLength;
    const double dt = 1.0 / hostRate;
    const double vibratoStep = e.vibratoHz * dt;

    for (int i = 0; i < count; ++i)
    {
        // Glide and vibrato: semitones and cents away from the note.
        double cents = 0.0;
        if (glideSemitones != 0.0)
        {
            cents += 100.0 * glideSemitones;
            glideSemitones = glideSemitones > 0.0 ? std::max (0.0, glideSemitones - glideStep)
                                                  : std::min (0.0, glideSemitones + glideStep);
        }
        if (e.vibratoCents > 0.0 && age > e.vibratoDelay)
        {
            const double fadeIn = std::min (1.0, (age - e.vibratoDelay) / 0.25);
            cents += e.vibratoCents * fadeIn * std::sin (2.0 * pi * vibratoPhase);
            vibratoPhase += vibratoStep;
            if (vibratoPhase >= 1.0)
                vibratoPhase -= 1.0;
        }
        age += dt;
        const double advance = cents == 0.0 ? base : base * std::exp2 (cents / 1200.0);

        if (tailPending && position >= sound.nucleusStart + 2.0 * std::max (sound.period, 48.0))
        {
            tailPending = false;
            skipToTail (sound.diphthong ? 0.20 : 0.08);
        }
        if (holding && position >= loopEnd)
        {
            // Wrap: carry on reading past the loop's end while the loop's
            // start, in the same phase, fades in.
            oldPosition = position;
            position -= sound.loopLength;
            crossfadeLength = std::max (1.0, sound.crossfade);
            crossfadeLeft = crossfadeLength;
        }
        if (position >= (double) sound.end - 1.0)
        {
            active = false;
            return;
        }

        float sample = read (position);
        if (crossfadeLeft > 0.0)
        {
            const auto fadeIn = (float) (1.0 - crossfadeLeft / crossfadeLength);
            sample = sample * fadeIn + read (oldPosition) * (1.0f - fadeIn);
            oldPosition += advance;
            crossfadeLeft -= advance;
        }

        if (fadeStep > 0.0f)
        {
            envelope -= fadeStep;
            if (envelope <= 0.0f)
            {
                active = false;
                return;
            }
        }
        else if (envelope < 1.0f)
        {
            envelope = std::min (1.0f, envelope + attackStep);
        }

        out[i] += sample * envelope * gain;
        position += advance;
    }
}
} // namespace singer
