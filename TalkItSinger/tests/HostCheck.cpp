// singer-host-check: loads a built TalkIt Singer (VST3 path or AU identifier)
// the way a DAW does, plays one held note, then a keyswitch and an
// eight-note phrase (four detached notes, four legato), writes the result to
// a WAV file and checks it: the plugin loads, every note sounds at its own
// pitch, the output is finite and silent again after the last release.
//
//   singer-host-check PLUGIN OUT.wav [MIDI_NOTE=69] [SAMPLE_RATE=48000]
//
// PLUGIN is "…/TalkIt Singer.vst3" or an AU identifier such as
// "AudioUnit:Synths/aumu,Tksg,Otrv". Exit status 0 when every check passes.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

namespace
{
void writeWav (const juce::File& file, const std::vector<float>& samples, int rate)
{
    std::ofstream out (file.getFullPathName().toStdString(), std::ios::binary);
    const auto put32 = [&out] (uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); };
    const auto put16 = [&out] (uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); };
    const auto bytes = (uint32_t) (samples.size() * 2);
    out.write ("RIFF", 4); put32 (36 + bytes); out.write ("WAVEfmt ", 8);
    put32 (16); put16 (1); put16 (1); put32 ((uint32_t) rate); put32 ((uint32_t) rate * 2); put16 (2); put16 (16);
    out.write ("data", 4); put32 (bytes);
    for (const auto s : samples)
        put16 ((uint16_t) (int16_t) std::lround (juce::jlimit (-1.0f, 1.0f, s) * 32767.0f));
}

/** Median fundamental over the loud frames, by autocorrelation with parabolic refinement. */
double medianF0 (const std::vector<float>& x, int rate)
{
    const int frame = rate / 20, hop = frame / 2;
    double peakRms = 0.0;
    std::vector<double> rms;
    for (size_t i = 0; i + (size_t) frame < x.size(); i += (size_t) hop)
    {
        double e = 0.0;
        for (int k = 0; k < frame; ++k) e += (double) x[i + (size_t) k] * x[i + (size_t) k];
        rms.push_back (std::sqrt (e / frame));
        peakRms = std::max (peakRms, rms.back());
    }
    std::vector<double> f0s;
    const int minLag = rate / 1000, maxLag = rate / 50;
    for (size_t f = 0; f < rms.size(); ++f)
    {
        if (rms[f] < 0.5 * peakRms) continue;
        const size_t start = f * (size_t) hop;
        std::vector<double> ac ((size_t) maxLag + 2, 0.0);
        for (int lag = minLag; lag <= maxLag + 1; ++lag)
            for (int k = 0; k + lag < frame; ++k)
                ac[(size_t) lag] += (double) x[start + (size_t) k] * x[start + (size_t) (k + lag)];
        int best = minLag;
        for (int lag = minLag; lag <= maxLag; ++lag)
            if (ac[(size_t) lag] > ac[(size_t) best]) best = lag;
        // The first peak within 85 % of the best avoids octave-low errors.
        for (int lag = minLag + 1; lag < best; ++lag)
            if (ac[(size_t) lag] > 0.85 * ac[(size_t) best] && ac[(size_t) lag] >= ac[(size_t) lag - 1] && ac[(size_t) lag] >= ac[(size_t) lag + 1])
            { best = lag; break; }
        const double a = ac[(size_t) best - 1], b = ac[(size_t) best], c = ac[(size_t) best + 1];
        const double shift = (a - 2 * b + c) != 0.0 ? 0.5 * (a - c) / (a - 2 * b + c) : 0.0;
        f0s.push_back (rate / (best + shift));
    }
    if (f0s.empty()) return 0.0;
    std::nth_element (f0s.begin(), f0s.begin() + (long) f0s.size() / 2, f0s.end());
    return f0s[f0s.size() / 2];
}

int run (const juce::StringArray& args)
{
    if (args.size() < 2)
    {
        std::puts ("usage: singer-host-check PLUGIN OUT.wav [MIDI_NOTE] [SAMPLE_RATE]");
        return 2;
    }
    const auto pluginId = args[0];
    const juce::File output (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
    const int note = args.size() > 2 ? args[2].getIntValue() : 69; // the held note
    const int rate = args.size() > 3 ? args[3].getIntValue() : 48000;
    const int block = 512;

    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* format : formats.getFormats())
        if (format->fileMightContainThisPluginType (pluginId))
            format->findAllTypesForFile (types, pluginId);
    if (types.isEmpty())
    {
        std::printf ("FAIL: no plugin found at %s\n", pluginId.toRawUTF8());
        return 1;
    }

    juce::String error;
    auto plugin = formats.createPluginInstance (*types[0], rate, block, error);
    if (plugin == nullptr)
    {
        std::printf ("FAIL: could not load %s: %s\n", pluginId.toRawUTF8(), error.toRawUTF8());
        return 1;
    }
    std::printf ("loaded %s (%s, %s)\n", plugin->getName().toRawUTF8(),
                 types[0]->pluginFormatName.toRawUTF8(), types[0]->manufacturerName.toRawUTF8());

    plugin->enableAllBuses();
    plugin->setRateAndBufferSizeDetails (rate, block);
    plugin->prepareToPlay (rate, block);

    const int channels = juce::jmax (1, plugin->getTotalNumOutputChannels());

    // The score: one held note, a keyswitch back to line 1, then the phrase.
    struct Event { int at; juce::MidiMessage message; };
    std::vector<Event> events;
    struct Sung { int note; int on; int off; };
    std::vector<Sung> notes;
    const auto seconds = [rate] (double s) { return (int) std::lround (s * rate); };
    const auto addNote = [&] (int n, double on, double off) {
        events.push_back ({ seconds (on), juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
        events.push_back ({ seconds (off), juce::MidiMessage::noteOff (1, n) });
        notes.push_back ({ n, seconds (on), seconds (off) });
    };
    addNote (note, 0.0, 1.5);
    events.push_back ({ seconds (2.9), juce::MidiMessage::noteOn (1, 0, (juce::uint8) 100) });
    events.push_back ({ seconds (2.95), juce::MidiMessage::noteOff (1, 0) });
    const int phrase[] = { 60, 62, 64, 65, 67, 65, 64, 62 };
    for (int i = 0; i < 8; ++i)
    {
        const double on = 3.0 + 0.4 * i;
        // The last four overlap the next note by 30 ms: legato.
        addNote (phrase[i], on, i < 4 ? on + 0.3 : on + 0.43);
    }
    const int total = seconds (3.0 + 0.4 * 8 + 1.5);

    std::vector<float> rendered;
    rendered.reserve ((size_t) total);
    juce::AudioBuffer<float> buffer (channels, block);
    for (int at = 0; at < total; at += block)
    {
        juce::MidiBuffer midi;
        for (const auto& e : events)
            if (e.at >= at && e.at < at + block)
                midi.addEvent (e.message, e.at - at);
        buffer.clear();
        plugin->processBlock (buffer, midi);
        for (int i = 0; i < block && at + i < total; ++i)
            rendered.push_back (buffer.getSample (0, i));
    }
    plugin->releaseResources();
    writeWav (output, rendered, rate);

    bool ok = true;
    const auto finite = std::all_of (rendered.begin(), rendered.end(), [] (float s) { return std::isfinite (s); });
    float peak = 0.0f;
    for (const auto s : rendered) peak = std::max (peak, std::abs (s));
    float tail = 0.0f;
    for (size_t i = (size_t) (total - rate / 2); i < rendered.size(); ++i) tail = std::max (tail, std::abs (rendered[i]));
    std::printf ("peak %.3f, tail %.5f -> %s\n", peak, tail, output.getFullPathName().toRawUTF8());
    if (! finite) { std::puts ("FAIL: non-finite samples"); ok = false; }
    if (peak > 1.0f) { std::puts ("FAIL: the output clips"); ok = false; }
    if (tail > 0.001f) { std::puts ("FAIL: still sounding a second after the last release"); ok = false; }

    for (const auto& n : notes)
    {
        // The vowel, after the onset's consonants and before the next note.
        const int from = n.on + rate / 8, to = std::min (n.off, n.on + rate * 3 / 10 + (n.off - n.on > rate ? rate : 0));
        std::vector<float> part (rendered.begin() + from, rendered.begin() + to);
        float notePeak = 0.0f;
        for (const auto s : part) notePeak = std::max (notePeak, std::abs (s));
        const double expected = juce::MidiMessage::getMidiNoteInHertz (n.note);
        const double f0 = medianF0 (part, rate);
        const double cents = f0 > 0.0 ? 1200.0 * std::log2 (f0 / expected) : 9999.0;
        std::printf ("  note %d at %.2f s: peak %.3f, F0 %.1f Hz (%+.0f cents)\n", n.note, (double) n.on / rate, notePeak, f0, cents);
        if (notePeak < 0.03f) { std::printf ("FAIL: note %d at %.2f s is (almost) silent\n", n.note, (double) n.on / rate); ok = false; }
        if (std::abs (cents) > 25.0) { std::printf ("FAIL: note %d at %.2f s is off pitch\n", n.note, (double) n.on / rate); ok = false; }
    }
    std::puts (ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::CharPointer_UTF8 (argv[i]));
    return run (args);
}
