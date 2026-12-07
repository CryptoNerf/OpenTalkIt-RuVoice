// singer-demo: sings a melody to a WAV file without a DAW, the way the plugin
// does (one syllable per note, the vowel held, legato into the next note).
//
//   singer-demo OUT.wav VOICE RULES "PHONEMES" "NOTES"
//
// VOICE is 0..19, or VOICE:RATE[:VOICING] (speaking rate, 0 normal 1 breathy 2 whispered); RULES is ru, en or es and PHONEMES a phoneme string, or
// RULES is "text" and PHONEMES Russian text (lines separated by '|'); NOTES is "MIDI:SECONDS ..." (MIDI 0 is a rest), each
// note held for 92 % of its time. Example:
//   singer-demo mama.wav 0 ru "MAA5MAX MIH5LAX RAA5MUW." "60:0.4 62:0.4 64:0.4 65:0.4 67:0.4 67:0.8"
//   singer-demo mama.wav 0 text "Мама мыла раму." "60:0.4 62:0.4 64:0.4 65:0.4 67:0.4 67:0.8"

#include "singer/Lyrics.h"
#include "singer/RussianText.h"
#include "singer/SyllableRenderer.h"
#include "singer/Voice.h"

#include <tispeech/capi.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

int main (int argc, char* argv[])
{
    if (argc < 6)
    {
        std::puts ("usage: singer-demo OUT.wav VOICE ru|en|es|text \"PHONEMES|LINE 2\" \"MIDI:SECONDS ...\"");
        return 2;
    }
    const std::string rulesName = argv[3];
    const auto rules = rulesName == "en" ? singer::SyllableRules::English
                     : rulesName == "es" ? singer::SyllableRules::Spanish
                                         : singer::SyllableRules::Russian;
    std::vector<std::string> lines;
    std::stringstream text (argv[4]);
    for (std::string line; std::getline (text, line, '|');)
        lines.push_back (line);
    const auto lyrics = rulesName == "text" ? singer::buildLyrics (singer::readRussian (lines).lines, rules)
                                            : singer::buildLyrics (lines, rules);
    for (size_t i = 0; i < lyrics.syllables.size(); ++i)
        std::printf ("%s%s", i == 0 ? "" : lyrics.syllables[i].startsWord ? " " : "-", lyrics.syllables[i].display.c_str());
    std::puts ("");
    if (lyrics.empty())
    {
        std::puts ("no syllables");
        return 1;
    }

    struct Note { int midi; double seconds; };
    std::vector<Note> notes;
    std::stringstream melody (argv[5]);
    for (std::string item; melody >> item;)
    {
        const auto colon = item.find (':');
        notes.push_back ({ std::atoi (item.substr (0, colon).c_str()),
                           colon == std::string::npos ? 0.5 : std::atof (item.substr (colon + 1).c_str()) });
    }

    constexpr int rate = 44100;
    std::array<singer::Voice, 4> voices;
    for (auto& v : voices)
        v.prepare (rate, 5.0);
    singer::VoiceSettings settings;
    settings.personality = std::atoi (argv[2]);
    // "11:225:2": voice 11, the engine's rate 225 (-1: the voice's own), whispered (1 breathy).
    if (const char* colon = std::strchr (argv[2], ':'))
    {
        settings.rate = std::atoi (colon + 1);
        if (const char* second = std::strchr (colon + 1, ':'))
            settings.voicing = std::atoi (second + 1);
    }
    settings.f0Perturb = 0;

    double total = 1.0;
    for (const auto& n : notes)
        total += n.seconds;
    std::vector<float> out ((size_t) (total * rate), 0.0f);

    singer::Voice* current = nullptr;
    size_t cursor = 0;
    int at = 0;
    const auto renderUntil = [&] (int to) {
        for (auto& v : voices)
            v.render (out.data() + at, to - at, 1.0);
        at = to;
    };
    for (const auto& n : notes)
    {
        const int noteEnd = at + (int) std::lround (n.seconds * rate);
        if (n.midi > 0)
        {
            if (current != nullptr && current->isActive())
                current->finishQuickly();
            singer::Voice* voice = nullptr;
            for (auto& v : voices)
                if (! v.isActive()) { voice = &v; break; }
            if (voice == nullptr)
            {
                voice = &voices[0] == current ? &voices[1] : &voices[0];
                voice->stopNow();
            }
            const auto& syllable = lyrics.syllables[cursor];
            cursor = (cursor + 1) % lyrics.syllables.size();
            const double hz = 440.0 * std::pow (2.0, (n.midi - 69) / 12.0);
            if (singer::renderSungSyllable (TISPEECH_LANG_ENGLISH, syllable.phonemes, settings, hz,
                                            voice->syllable()) == TISPEECH_OK)
            {
                voice->start (0.8f, true);
                current = voice;
            }
            const auto& r = voice->syllable();
            std::printf ("%-8s %d  %s: start %d nucleus %d..%d end %d period %.3f (expected %.3f) corr %.4f loop %.1f+%.1f\n",
                         syllable.display.c_str(), n.midi, syllable.phonemes.c_str(), r.start, r.nucleusStart, r.nucleusEnd,
                         r.end, r.period, singer::engineRate / std::lround (hz), r.pitchCorrection, r.loopStart, r.loopLength);
            renderUntil (at + (int) std::lround (n.seconds * 0.92 * rate));
            if (current != nullptr)
                current->release();
        }
        renderUntil (noteEnd);
    }
    renderUntil ((int) out.size());

    std::ofstream file (argv[1], std::ios::binary);
    const auto put32 = [&file] (uint32_t v) { file.write (reinterpret_cast<const char*> (&v), 4); };
    const auto put16 = [&file] (uint16_t v) { file.write (reinterpret_cast<const char*> (&v), 2); };
    const auto bytes = (uint32_t) (out.size() * 2);
    file.write ("RIFF", 4); put32 (36 + bytes); file.write ("WAVEfmt ", 8);
    put32 (16); put16 (1); put16 (1); put32 (rate); put32 (rate * 2); put16 (2); put16 (16);
    file.write ("data", 4); put32 (bytes);
    for (const auto s : out)
        put16 ((uint16_t) (int16_t) std::lround (std::fmax (-1.0, std::fmin (1.0, s)) * 32767.0));
    return 0;
}
