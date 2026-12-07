#pragma once

// One sung syllable playing at the host's rate: the onset, the nucleus held
// in its loop while the note is down, then the rest of the nucleus and the
// coda. Pitch moves (bend, vibrato, glide) change the playback rate.
// Real-time safe: render() neither allocates nor locks.

#include "singer/SyllableRenderer.h"

namespace singer
{
/** How the 11,025 Hz sound is read at the host's rate (ARCHITECTURE.md, D7). */
enum class Interpolation
{
    Hold,   // "Raw": each sample held, the 8-bit original as it was
    Linear, // "Lo-fi": linear, the grain of the original kept
    Sinc,   // "Clean": windowed sinc, no images above 5 kHz
};

/** What a note starts with. */
struct Articulation
{
    float gain = 1.0f;
    bool hold = true;              // loop the nucleus until release()
    double attackSeconds = 0.002;
    double glideSemitones = 0.0;   // start this far from the note and slide to it
    double glideSeconds = 0.0;
};

/** What changes while notes sound: the same for every voice. */
struct Expression
{
    double bend = 1.0;             // playback-rate factor of the pitch wheel
    double vibratoCents = 0.0;     // depth, either way
    double vibratoHz = 5.5;
    double vibratoDelay = 0.3;     // seconds after the note starts; it then fades in over 0.25 s
    Interpolation interpolation = Interpolation::Linear;
};

class Voice
{
public:
    /** Sets the host rate and reserves `seconds` of engine audio. Not real-time. */
    void prepare (double hostRate, double seconds);

    /** The buffer to render the next syllable into, before start(). Only while the voice is idle. */
    RenderedSyllable& syllable() { return sound; }

    /** Starts the syllable in syllable(). */
    void start (const Articulation& articulation);
    void start (float level, bool hold) { start (Articulation { level, hold }); }

    /**
     * Note-off: stops looping; the vowel's last 80 ms (200 ms for a diphthong)
     * and the coda play out. An open syllable (no coda) given `ringSeconds`
     * instead keeps its vowel and fades it out over that time.
     */
    void release (double ringSeconds = -1.0);

    /** The next note comes: skips to the coda and fades it out within `maxSeconds`. */
    void finishQuickly (double maxSeconds = 0.12);

    /** Fades out over `seconds` from now. */
    void fadeOut (double seconds);

    /** Silences the voice at once, so its buffer can be reused. */
    void stopNow() { active = false; holding = false; }

    bool isActive() const { return active; }
    bool isHeld() const { return active && holding && fadeStep <= 0.0f; }

    /** Adds the voice to `out`. */
    void render (float* out, int count, const Expression& expression);
    void render (float* out, int count, double bend) { render (out, count, Expression { bend }); }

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
    Interpolation interpolation = Interpolation::Linear;

    double age = 0.0;           // seconds since start
    double vibratoPhase = 0.0;  // cycles
    double glideSemitones = 0.0;
    double glideStep = 0.0;     // semitones a host sample
};
} // namespace singer
