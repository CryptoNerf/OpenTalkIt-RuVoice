#include "singer/Voice.h"

#include <algorithm>
#include <cmath>

namespace singer
{
void Voice::prepare (double rate, double seconds)
{
    hostRate = rate;
    sound.samples.reserve ((size_t) (engineRate * seconds));
    attackStep = (float) (1.0 / (0.002 * hostRate));
    active = false;
}

void Voice::start (float newGain, bool hold)
{
    active = sound.end > sound.start + 1;
    holding = hold && sound.hasLoop();
    gain = newGain;
    position = sound.start;
    crossfadeLeft = 0.0;
    envelope = 0.0f;
    fadeStep = 0.0f;
    tailPending = false;
}

void Voice::release()
{
    if (! active || ! holding)
        return;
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
    // Linear interpolation: keeps the original's 11 kHz grain (D7, "Lo-fi").
    const auto index = (size_t) at;
    const auto frac = (float) (at - (double) index);
    const float a = sound.samples[index];
    return a + frac * (sound.samples[index + 1] - a);
}

void Voice::render (float* out, int count, double bend)
{
    if (! active)
        return;
    const double advance = engineRate / hostRate * sound.pitchCorrection * bend;
    const double loopEnd = sound.loopStart + sound.loopLength;

    for (int i = 0; i < count; ++i)
    {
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
