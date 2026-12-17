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

void ChunkyProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampler.prepare (sr);
    recorder.prepare (sr, 30.0);          // up to 30 s per take, allocated here, never on the audio thread
    inputCopy.setSize (2, samplesPerBlock > 0 ? samplesPerBlock : 4096);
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

    publish (data);
    sampleFile = f;
    return true;
}

void ChunkyProcessor::publish (std::shared_ptr<chunky::dsp::SampleData> data)
{
    keepAlive.push_back (data);
    currentSample.store (data.get());
    if (keepAlive.size() > 4) keepAlive.erase (keepAlive.begin());   // old buffers outlive any in-flight block
}

void ChunkyProcessor::handleAsyncUpdate()
{
    const size_t n = recorder.length();
    if (n >= 4)
    {
        auto data = std::make_shared<chunky::dsp::SampleData>();
        data->sampleRate = recorder.sampleRate();
        data->left.assign (recorder.leftData(), recorder.leftData() + n);
        data->right.assign (recorder.rightData(), recorder.rightData() + n);
        publish (data);
        sampleFile = juce::File();   // a take has no file on disk yet (saving to slots comes with presets)
        for (auto* id : { "start", "end" })   // a new take plays in full
            if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
    }
    if (autoStopped.exchange (false))
        if (auto* prm = apvts.getParameter ("record")) prm->setValueNotifyingHost (0.0f);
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
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) { buffer.clear(); return; }

    // keep the track input for recording before we replace the buffer with the sampler's output
    const bool wantRecord = raw ("record") >= 0.5f;
    if (inputCopy.getNumSamples() >= numSamples)
        for (int ch = 0; ch < 2; ++ch)
            inputCopy.copyFrom (ch, 0, buffer, juce::jmin (ch, buffer.getNumChannels() - 1), 0, numSamples);
    buffer.clear();

    if (wantRecord && ! wasRecording) recorder.start();
    if (! wantRecord && wasRecording) { if (recorder.stop()) triggerAsyncUpdate(); }
    wasRecording = wantRecord;

    // Split the block at each note event so notes start sample-accurately.
    chunky::dsp::SamplerParams sp;
    sp.speed = raw ("speed");  sp.pitchSemis = raw ("pitch");
    sp.volume = raw ("volume") * raw ("master"); sp.pan = raw ("pan");
    sp.start = raw ("start");  sp.end = raw ("end");
    sp.attack = raw ("attack"); sp.release = raw ("release");
    sp.loop = raw ("loop") >= 0.5f; sp.sustain = raw ("sustain") >= 0.5f;
    sp.padMode = raw ("padMode") >= 0.5f;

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
    renderTo (numSamples);

    if (recorder.isRecording())
    {
        const bool resample = raw ("resample") >= 0.5f;     // Re-Sample records our own output
        if (resample)
        {
            if (recorder.push (L, R, numSamples)) { autoStopped = true; wasRecording = false; triggerAsyncUpdate(); }
        }
        else if (inputCopy.getNumSamples() >= numSamples)
        {
            const float g = raw ("inGain");
            inputCopy.applyGain (0, numSamples, g);
            inputCopy.applyGain (1, numSamples, g);
            if (recorder.push (inputCopy.getReadPointer (0), inputCopy.getReadPointer (1), numSamples))
            { autoStopped = true; wasRecording = false; triggerAsyncUpdate(); }
        }
    }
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
        if (auto* rec = apvts.getParameter ("record")) rec->setValueNotifyingHost (0.0f);   // never resume recording on load
    }
}

juce::AudioProcessorEditor* ChunkyProcessor::createEditor() { return new ChunkyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChunkyProcessor(); }
