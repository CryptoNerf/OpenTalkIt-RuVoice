#pragma once

// Renders a syllable with the TalkIt_OSS engine at a note's pitch and finds
// its parts: the onset before the nucleus, the nucleus with a seamless loop in
// its steady middle, and the coda after it. See docs/ARCHITECTURE.md, D5.

#include <cstdint>
#include <string>
#include <vector>

namespace singer
{
constexpr double engineRate = 11025.0;

/** The engine's voice controls; -1 keeps the personality's own value. */
struct VoiceSettings
{
    int personality = 0;     // 0..19
    int rate = -1;           // speaking rate, 20..500
    int voicing = -1;        // 0 normal, 1 breathy, 2 whispered
    int f0Perturb = -1;
    int vowelFactor = -1;
    int glottalSource = -1;
};

struct RenderedSyllable
{
    std::vector<float> samples;   // engine rate, -1..1
    int start = 0;                // first sample worth playing: the engine leads with ~80 ms of silence
    int end = 0;                  // after the last sound
    int nucleusStart = -1;        // -1: no nucleus (a word without a vowel, or whole text)
    int nucleusEnd = -1;
    bool diphthong = false;
    bool open = false;            // nothing after the nucleus: the vowel can ring out
    double period = 0.0;          // of the nucleus, engine samples; 0 when unknown
    double loopStart = 0.0;       // engine samples
    double loopLength = 0.0;      // a whole number of periods; 0: no loop
    double crossfade = 0.0;       // engine samples, for the loop seam and the jumps
    double pitchCorrection = 1.0; // playback-rate factor that puts the nucleus exactly on the note

    bool hasLoop() const { return loopLength > 0.0; }
};

/**
 * Renders `phonemes` (one syllable, or any phoneme string) monotone at `hz`
 * (hz <= 0: at the voice's own pitch, without a loop).
 * With `findLoop`, also measures the nucleus's period and places the loop.
 * Reuses `out`'s storage, so it does not allocate once that is large enough
 * (the engine itself still does). Returns the engine's error, or 0.
 */
int32_t renderSyllable (uint32_t language, const std::string& phonemes, const VoiceSettings& voice,
                        double hz, bool monotone, bool findLoop, RenderedSyllable& out);

/**
 * One syllable to hold: monotone, with its loop. When the vowel is too short
 * to loop (an unstressed vowel at a fast consonant rate lasts ~40 ms), renders
 * it again stressed and long, and then also slowly, so a held note never
 * falls silent.
 */
int32_t renderSungSyllable (uint32_t language, const std::string& phonemes, const VoiceSettings& voice, double hz,
                            RenderedSyllable& out);

/** The period of `x` near `expected` samples, measured over [from, to), or 0. */
double measurePeriod (const float* x, int from, int to, double expected);
} // namespace singer
