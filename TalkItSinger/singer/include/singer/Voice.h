#pragma once

// One sung syllable playing at the host's rate: the onset, the nucleus held
// in its loop while the note is down, then the rest of the nucleus and the
// coda. Real-time safe: render() neither allocates nor locks.

#include "singer/SyllableRenderer.h"

namespace singer
{
class Voice
{
public:
    /** Sets the host rate and reserves `seconds` of engine audio. Not real-time. */
    void prepare (double hostRate, double seconds);

    /** The buffer to render the next syllable into, before start(). Only while the voice is idle. */
    RenderedSyllable& syllable() { return sound; }

    /** Starts the syllable in syllable(); `hold` loops its nucleus until release(). */
    void start (float gain, bool hold);

    /** Note-off: stops looping; the vowel's last 80 ms (200 ms for a diphthong) and the coda play out. */
    void release();

    /** The next note comes: skips to the coda and fades it out within `maxSeconds`. */
    void finishQuickly (double maxSeconds = 0.12);

    /** Fades out over `seconds` from now. */
    void fadeOut (double seconds);

    /** Silences the voice at once, so its buffer can be reused. */
    void stopNow() { active = false; holding = false; }

    bool isActive() const { return active; }
    bool isHeld() const { return active && holding; }

    /** Adds the voice to `out`. `bend` multiplies the playback rate (pitch bend). */
    void render (float* out, int count, double bend);

private:
    float read (double position) const;
    void jumpTo (double position);
    /** Jumps, in phase, to `seconds` before the nucleus ends, if that is ahead. */
    void skipToTail (double seconds);

    RenderedSyllable sound;
    double hostRate = 44100.0;
    double position = 0.0;     // engine samples
    double oldPosition = 0.0;  // the read being faded out during a crossfade
    double crossfadeLeft = 0.0; // engine samples
    double crossfadeLength = 1.0;
    bool active = false;
    bool holding = false;
    bool tailPending = false;   // released: skip to the vowel's end once the nucleus has begun
    float gain = 1.0f;
    float envelope = 0.0f;
    float attackStep = 0.0f;
    float fadeStep = 0.0f;     // > 0 while fading out
};
} // namespace singer
