#include "PluginProcessor.h"
#include "../ui/PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout ChunkyProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& d : ids::all)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { d.id, 1 }, d.name,
            juce::NormalisableRange<float> (d.min, d.max), d.def));
    return layout;
}

ChunkyProcessor::ChunkyProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < ids::numParams; ++i)
        paramByIndex[i] = apvts.getParameter (ids::all[i].id);
    formats.registerBasicFormats();
}

void ChunkyProcessor::prepareToPlay (double sr, int)
{
    sampler.prepare (sr);
    keyboardState.reset();
}

bool ChunkyProcessor::loadSample (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 48000 * 60 * 10)
        return false;

    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
    reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);

    auto data = std::make_shared<chunky::dsp::SampleData>();
    data->sampleRate = reader->sampleRate;
    const int n = buf.getNumSamples();
    data->left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
    data->right.assign (buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0),
                        buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0) + n);

    keepAlive.push_back (data);
    currentSample.store (data.get());
    if (keepAlive.size() > 4) keepAlive.erase (keepAlive.begin());   // old buffers outlive any in-flight block
    sampleFile = f;
    return true;
}

bool ChunkyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ChunkyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // MIDI controllers: learn + drive mapped parameters
    for (const auto meta : midi)
    {
        int p; float v;
        if (midiLearn.handleMidi (meta.getMessage(), p, v))
            if (auto* param = paramByIndex[p])
                param->setValueNotifyingHost (v);
    }

    // On-screen keyboard events join the incoming MIDI
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    sampler.setSample (currentSample.load());
    buffer.clear();
    if (buffer.getNumChannels() < 2) return;

    // Split the block at each note event so notes start sample-accurately.
    chunky::dsp::SamplerParams sp;
    sp.speed = raw ("speed");  sp.pitchSemis = raw ("pitch");
    sp.volume = raw ("volume") * raw ("master"); sp.pan = raw ("pan");
    sp.start = raw ("start");  sp.end = raw ("end");
    sp.attack = raw ("attack"); sp.release = raw ("release");
    sp.loop = raw ("loop") >= 0.5f; sp.sustain = raw ("sustain") >= 0.5f;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end > pos) { sampler.render (sp, L + pos, R + pos, end - pos); pos = end; }
    };
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        renderTo (meta.samplePosition);
        if (m.isNoteOn())       sampler.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) sampler.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) sampler.allNotesOff();
    }
    renderTo (buffer.getNumSamples());
}

void ChunkyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.appendChild (midiLearn.toValueTree(), nullptr);
    state.setProperty ("samplePath", sampleFile.getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ChunkyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (auto map = state.getChildWithName ("MIDIMAP"); map.isValid())
        {
            midiLearn.fromValueTree (map);
            state.removeChild (map, nullptr);
        }
        const juce::File f (state.getProperty ("samplePath").toString());
        if (f.existsAsFile()) loadSample (f);
        apvts.replaceState (state);
    }
}

juce::AudioProcessorEditor* ChunkyProcessor::createEditor() { return new ChunkyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChunkyProcessor(); }
