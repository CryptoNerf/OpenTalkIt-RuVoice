// singer-host-check: loads a built TalkIt Singer (VST3 path or AU identifier)
// the way a DAW does, plays one held note, then a keyswitch and an
// eight-note phrase (four detached notes, four legato), writes the result to
// a WAV file and checks it: the plugin loads, every note sounds at its own
// pitch, the output is finite and silent again after the last release.
//
//   singer-host-check PLUGIN OUT.wav [MIDI_NOTE=69] [SAMPLE_RATE=48000] [PRESET=0]
//   singer-host-check render PLUGIN.vst3 SONG.mid LYRICS.txt OUT.wav [PRESET=0] [SAMPLE_RATE=48000]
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

/** A host transport that plays from bar 1, so the lyrics start at their first syllable. */
class Transport final : public juce::AudioPlayHead
{
public:
    double seconds = 0.0;
    double bpm = 120.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (true);
        info.setBpm (bpm);
        info.setTimeInSeconds (seconds);
        info.setPpqPosition (seconds * bpm / 60.0);
        return info;
    }
};

/**
 * Puts the lyrics into a hosted VST3's state: the plugin's own state (TalkIt
 * Singer's XML) sits base64-encoded in the host's "IComponent" element.
 */
bool setLyrics (juce::AudioPluginInstance& plugin, const juce::String& text, int textMode)
{
    juce::MemoryBlock hostState;
    plugin.getStateInformation (hostState);
    auto host = juce::AudioProcessor::getXmlFromBinary (hostState.getData(), (int) hostState.getSize());
    auto* component = host != nullptr ? host->getChildByName ("IComponent") : nullptr;
    if (component == nullptr)
        return false;
    juce::MemoryBlock own;
    if (! own.fromBase64Encoding (component->getAllSubText().trim()))
        return false;
    auto state = juce::AudioProcessor::getXmlFromBinary (own.getData(), (int) own.getSize());
    if (state == nullptr)
        return false;
    state->setAttribute ("text", text);
    state->setAttribute ("textMode", textMode);
    juce::MemoryBlock patched;
    juce::AudioProcessor::copyXmlToBinary (*state, patched);
    component->deleteAllTextElements();
    component->addTextElement (patched.toBase64Encoding());
    host->removeChildElement (host->getChildByName ("IEditController"), true);
    juce::MemoryBlock newState;
    juce::AudioProcessor::copyXmlToBinary (*host, newState);
    plugin.setStateInformation (newState.getData(), (int) newState.getSize());
    return true;
}

/**
 *   singer-host-check render PLUGIN.vst3 SONG.mid LYRICS.txt OUT.wav [PRESET=0] [SAMPLE_RATE=48000]
 *
 * Plays a MIDI file through the plugin with the given Russian lyrics, as a DAW
 * would with the transport running, and writes the result.
 */
int renderSong (const juce::StringArray& args)
{
    if (args.size() < 4)
    {
        std::puts ("usage: singer-host-check render PLUGIN.vst3 SONG.mid LYRICS.txt OUT.wav [PRESET] [SAMPLE_RATE]");
        return 2;
    }
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto pluginId = args[0];
    const auto midiFile = cwd.getChildFile (args[1]);
    const auto lyrics = cwd.getChildFile (args[2]).loadFileAsString();
    const auto output = cwd.getChildFile (args[3]);
    const int rate = args.size() > 5 ? args[5].getIntValue() : 48000;
    const int block = 512;

    juce::MidiFile song;
    {
        juce::FileInputStream in (midiFile);
        if (! in.openedOk() || ! song.readFrom (in))
        {
            std::printf ("FAIL: cannot read %s\n", midiFile.getFullPathName().toRawUTF8());
            return 1;
        }
    }
    double bpm = 120.0;
    {
        juce::MidiMessageSequence tempos;
        song.findAllTempoEvents (tempos);
        if (tempos.getNumEvents() > 0)
            bpm = 60.0 / tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote();
    }
    song.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence notes;
    for (int t = 0; t < song.getNumTracks(); ++t)
        notes.addSequence (*song.getTrack (t), 0.0);
    notes.sort();

    juce::AudioPluginFormatManager formats;
    juce::addDefaultFormatsToManager (formats);
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* format : formats.getFormats())
        if (format->fileMightContainThisPluginType (pluginId))
            format->findAllTypesForFile (types, pluginId);
    juce::String error;
    auto plugin = types.isEmpty() ? nullptr : formats.createPluginInstance (*types[0], rate, block, error);
    if (plugin == nullptr)
    {
        std::printf ("FAIL: could not load %s %s\n", pluginId.toRawUTF8(), error.toRawUTF8());
        return 1;
    }
    if (args.size() > 4)
        plugin->setCurrentProgram (args[4].getIntValue());
    if (! setLyrics (*plugin, lyrics, 3))
    {
        std::puts ("FAIL: could not set the lyrics (render needs the VST3)");
        return 1;
    }
    std::printf ("loaded %s, preset %s, %.0f BPM\n", plugin->getName().toRawUTF8(),
                 plugin->getProgramName (plugin->getCurrentProgram()).toRawUTF8(), bpm);

    Transport transport;
    transport.bpm = bpm;
    plugin->setPlayHead (&transport);
    plugin->enableAllBuses();
    plugin->setRateAndBufferSizeDetails (rate, block);
    plugin->prepareToPlay (rate, block);
    // The text is read again off the audio thread; let it settle.
    juce::Thread::sleep (200);

    const int channels = juce::jmax (1, plugin->getTotalNumOutputChannels());
    const int total = (int) std::lround ((notes.getEndTime() + 2.0) * rate);
    std::vector<float> left, right;
    juce::AudioBuffer<float> buffer (channels, block);
    int next = 0;
    for (int at = 0; at < total; at += block)
    {
        transport.seconds = (double) at / rate;
        juce::MidiBuffer midi;
        for (; next < notes.getNumEvents(); ++next)
        {
            const auto& m = notes.getEventPointer (next)->message;
            const int sample = (int) std::lround (m.getTimeStamp() * rate);
            if (sample >= at + block)
                break;
            if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel())
                midi.addEvent (m, juce::jmax (0, sample - at));
        }
        buffer.clear();
        plugin->processBlock (buffer, midi);
        for (int i = 0; i < block && at + i < total; ++i)
        {
            left.push_back (buffer.getSample (0, i));
            right.push_back (buffer.getSample (juce::jmin (1, channels - 1), i));
        }
    }
    plugin->releaseResources();
    plugin->setPlayHead (nullptr);

    std::vector<float> mono (left.size());
    float peak = 0.0f;
    for (size_t i = 0; i < left.size(); ++i)
    {
        mono[i] = 0.5f * (left[i] + right[i]);
        peak = std::max (peak, std::abs (mono[i]));
    }
    writeWav (output, mono, rate);
    std::printf ("%.1f s, peak %.3f -> %s\n", (double) mono.size() / rate, peak, output.getFullPathName().toRawUTF8());
    return std::all_of (mono.begin(), mono.end(), [] (float s) { return std::isfinite (s); }) && peak > 0.01f ? 0 : 1;
}

int run (const juce::StringArray& args)
{
    if (args.size() > 0 && args[0] == "render")
    {
        auto rest = args;
        rest.remove (0);
        return renderSong (rest);
    }
    if (args.size() < 2)
    {
        std::puts ("usage: singer-host-check PLUGIN OUT.wav [MIDI_NOTE] [SAMPLE_RATE] [PRESET]");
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

    if (args.size() > 4)
    {
        plugin->setCurrentProgram (args[4].getIntValue());
        std::printf ("preset %d: %s\n", plugin->getCurrentProgram(), plugin->getProgramName (plugin->getCurrentProgram()).toRawUTF8());
    }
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
