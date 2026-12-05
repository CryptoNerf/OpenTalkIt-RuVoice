// singer-host-check: loads a built TalkIt Singer (VST3 path or AU identifier)
// the way a DAW does, plays one note, writes the result to a WAV file and
// checks it: the plugin loads, the note sounds, the pitch is the note's, the
// output is finite and silent again after the release.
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
    const int note = args.size() > 2 ? args[2].getIntValue() : 69;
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
    const int noteOffAt = rate * 3 / 2, total = rate * 3;
    std::vector<float> rendered;
    rendered.reserve ((size_t) total);
    juce::AudioBuffer<float> buffer (channels, block);
    for (int at = 0; at < total; at += block)
    {
        juce::MidiBuffer midi;
        if (at == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        if (noteOffAt >= at && noteOffAt < at + block)
            midi.addEvent (juce::MidiMessage::noteOff (1, note), noteOffAt - at);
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
    for (size_t i = (size_t) (rate * 2.5); i < rendered.size(); ++i) tail = std::max (tail, std::abs (rendered[i]));
    const double expected = juce::MidiMessage::getMidiNoteInHertz (note);
    const double f0 = medianF0 (rendered, rate);
    const double cents = f0 > 0.0 ? 1200.0 * std::log2 (f0 / expected) : 9999.0;

    std::printf ("peak %.3f, tail %.5f, F0 %.1f Hz (note %d = %.1f Hz, %+.0f cents) -> %s\n",
                 peak, tail, f0, note, expected, cents, output.getFullPathName().toRawUTF8());
    if (! finite) { std::puts ("FAIL: non-finite samples"); ok = false; }
    if (peak < 0.05f) { std::puts ("FAIL: the note is (almost) silent"); ok = false; }
    if (peak > 1.0f) { std::puts ("FAIL: the output clips"); ok = false; }
    if (tail > 0.001f) { std::puts ("FAIL: still sounding a second after the release"); ok = false; }
    if (std::abs (cents) > 25.0) { std::puts ("FAIL: the pitch is not the note's"); ok = false; }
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
