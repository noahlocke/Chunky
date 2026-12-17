#include "PluginProcessor.h"
#include "../ui/PluginEditor.h"
#include "DefaultMidiMap.h"

using chunky::SlotStore;

juce::AudioProcessorValueTreeState::ParameterLayout ChunkyProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& d : ids::all)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { d.id, 1 }, d.name,
            d.step > 0.0f ? juce::NormalisableRange<float> (d.min, d.max, d.step)
                          : juce::NormalisableRange<float> (d.min, d.max), d.def));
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
    audioFormats.registerBasicFormats();
    for (auto& d : chunky::defaultMidiMap) midiLearn.map (d.cc, ids::indexOf (d.paramID));

    // Safe start: the Buffer holds a built-in sine (250 ms, 256 Hz = a whole number of cycles at 48 kHz).
    auto sine = std::make_shared<chunky::dsp::SampleData>();
    sine->sampleRate = 48000.0;
    sine->left.resize (12000);
    for (size_t i = 0; i < sine->left.size(); ++i)
        sine->left[i] = 0.8f * std::sin (juce::MathConstants<float>::twoPi * 256.0f * (float) i / 48000.0f);
    sine->right = sine->left;
    store.setSample (0, 0, SlotStore::bufferSlot, sine);
}

void ChunkyProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampler.prepare (sr);
    fx.prepare (sr);
    looper.prepare (sr, 60.0);            // up to 60 s of loop, allocated here
    masterComp.prepare (sr);
    recorder.prepare (sr, 30.0);          // up to 30 s per take; allocated here, never on the audio thread
    inputCopy.setSize (2, samplesPerBlock > 0 ? samplesPerBlock : 4096);
    keyboardState.reset();
}

bool ChunkyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

ChunkyProcessor::Selection ChunkyProcessor::getSelection() const
{
    return { juce::roundToInt (raw ("engine")), juce::roundToInt (raw ("bank")), juce::roundToInt (raw ("slot")) };
}

void ChunkyProcessor::setParam (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

void ChunkyProcessor::setSelection (int e, int b, int s)
{
    setParam ("engine", (float) e); setParam ("bank", (float) b); setParam ("slot", (float) s);
}

juce::String ChunkyProcessor::getSelectedSampleName() const
{
    const auto s = getSelection();
    const int slot = juce::jmin (s.slot, SlotStore::numSlots);
    const auto f = slotFiles[s.slot >= SlotStore::bufferSlot ? 0 : s.engine][s.slot >= SlotStore::bufferSlot ? 0 : s.bank][slot];
    if (! store.hasSample (s.engine, s.bank, s.slot)) return "empty";
    return f.getFileName().isEmpty() ? (s.slot >= SlotStore::bufferSlot ? "Buffer (take / built-in sine)" : "sample") : f.getFileName();
}

bool ChunkyProcessor::loadSample (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> reader (audioFormats.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 48000 * 60 * 10)
        return false;

    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
    reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);

    auto data = std::make_shared<chunky::dsp::SampleData>();
    data->sampleRate = reader->sampleRate;
    const int n = buf.getNumSamples();
    const int rch = buf.getNumChannels() > 1 ? 1 : 0;
    data->left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
    data->right.assign (buf.getReadPointer (rch), buf.getReadPointer (rch) + n);

    const auto s = getSelection();
    store.setSample (s.engine, s.bank, s.slot, data);
    slotFiles[s.slot >= SlotStore::bufferSlot ? 0 : s.engine][s.slot >= SlotStore::bufferSlot ? 0 : s.bank][juce::jmin (s.slot, SlotStore::numSlots)] = f;
    return true;
}

int ChunkyProcessor::cubbiSlotForNote (int note)
{
    static const int whiteIndex[12] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
    const int rel = note - 48;                       // C3 = key 1
    if (rel < 0) return -1;
    const int w = whiteIndex[rel % 12];
    const int idx = (rel / 12) * 7 + w;
    return (w < 0 || idx >= SlotStore::numSlots) ? -1 : idx;
}

void ChunkyProcessor::handleAsyncUpdate()
{
    // 1. A finished take lands in the Buffer and becomes the current sound.
    if (takeReady.exchange (false) && recorder.length() >= 4)
    {
        auto data = std::make_shared<chunky::dsp::SampleData>();
        data->sampleRate = recorder.sampleRate();
        const size_t n = recorder.length();
        data->left.assign (recorder.leftData(), recorder.leftData() + n);
        data->right.assign (recorder.rightData(), recorder.rightData() + n);
        store.setSample (0, 0, SlotStore::bufferSlot, data);
        store.at (0, 0, SlotStore::bufferSlot).settings.store ({});
        slotFiles[0][0][SlotStore::numSlots] = juce::File();
        setSelection (SlotStore::Jammi, 0, SlotStore::bufferSlot);
    }
    if (autoStopped.exchange (false)) setParam ("record", 0.0f);

    // 2. Selection changed: show the new slot's stored settings on the controls.
    const auto sel = getSelection();
    const int key = (sel.engine * SlotStore::numBanks + sel.bank) * 15 + sel.slot;
    const auto cfg = store.at (sel.engine, sel.bank, sel.slot).settings.load();
    setParam ("speed", cfg.speed);   setParam ("volume", cfg.volume); setParam ("pan", cfg.pan);
    setParam ("start", cfg.start);   setParam ("end", cfg.end);
    setParam ("attack", cfg.attack); setParam ("decay", cfg.decay);
    setParam ("loop", cfg.loop ? 1.0f : 0.0f); setParam ("sustain", cfg.sustain ? 1.0f : 0.0f);
    if (key == lastSelKey.load()) loadPending = false;   // otherwise the audio thread has seen a newer change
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
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    // Slot selection: when it changes, the controls reload from the slot; otherwise the controls write into it.
    const auto sel = getSelection();
    const int key = (sel.engine * SlotStore::numBanks + sel.bank) * 15 + sel.slot;
    if (key != lastSelKey.load()) { lastSelKey = key; loadPending = true; triggerAsyncUpdate(); }
    if (! loadPending.load())
    {
        chunky::dsp::SlotSettings s;
        s.speed = raw ("speed"); s.volume = raw ("volume"); s.pan = raw ("pan");
        s.start = raw ("start"); s.end = raw ("end"); s.attack = raw ("attack"); s.decay = raw ("decay");
        s.loop = raw ("loop") >= 0.5f; s.sustain = raw ("sustain") >= 0.5f;
        store.at (sel.engine, sel.bank, sel.slot).settings.store (s);
    }

    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) { buffer.clear(); return; }

    if (inputCopy.getNumSamples() >= numSamples)
        for (int ch = 0; ch < 2; ++ch)
            inputCopy.copyFrom (ch, 0, buffer, juce::jmin (ch, buffer.getNumChannels() - 1), 0, numSamples);
    buffer.clear();

    const bool recMode = raw ("recMode") >= 0.5f;
    const bool wantRecord = raw ("record") >= 0.5f && recMode;   // the record key only records in Record mode
    if (wantRecord && ! wasRecording) recorder.start();
    if (! wantRecord && wasRecording && recorder.stop()) { takeReady = true; triggerAsyncUpdate(); }
    wasRecording = wantRecord;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    int pos = 0;
    auto renderTo = [&] (int end) { if (end > pos) { sampler.render (L + pos, R + pos, end - pos); pos = end; } };

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        renderTo (meta.samplePosition);
        if (m.isNoteOn())
        {
            looper.noteTriggered();
            if (sel.engine == SlotStore::Jammi)
            {
                auto& slot = store.at (sel.engine, sel.bank, sel.slot);
                sampler.noteOn (m.getNoteNumber(), m.getFloatVelocity(), slot.sample.load(), &slot.settings, false);
            }
            else if (const int k = cubbiSlotForNote (m.getNoteNumber()); k >= 0)
            {
                auto& slot = store.at (SlotStore::Cubbi, sel.bank, k);
                sampler.noteOn (m.getNoteNumber(), m.getFloatVelocity(), slot.sample.load(), &slot.settings, true);
            }
        }
        else if (m.isNoteOff()) sampler.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) sampler.allNotesOff();
    }
    renderTo (numSamples);

    // Monitor routing (guidebook: three positions)
    //   0 dry : the input is heard on its own, only while in Record mode
    //   1 wet : in Record mode the input also runs through the FX chain with everything else
    //   2 FX send: the input always runs through the FX chain (use the plugin as an effect)
    const int route = juce::roundToInt (raw ("monitorRoute"));
    const bool haveInput = inputCopy.getNumSamples() >= numSamples;
    const float inG = raw ("inGain");
    if (haveInput && ((route == 1 && recMode) || route == 2))
        for (int ch = 0; ch < 2; ++ch) buffer.addFrom (ch, 0, inputCopy, ch, 0, numSamples, inG);

    // Looper keys: a 0 -> 1 edge is a press. Shift+Play lowers the overdub level, Shift+Loop raises it.
    {
        auto schmitt = [] (float v, bool prev) { return v > 0.66f ? true : (v < 0.33f ? false : prev); };
        const bool lk = schmitt (raw ("loopKey"), prevLoopKey), pk = schmitt (raw ("playKey"), prevPlayKey), sh = raw ("shiftHeld") >= 0.5f;
        auto stepDecay = [this] (float d)
        {
            if (auto* prm = apvts.getParameter ("loopDecay"))
                prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, prm->getValue() + d));
        };
        if (lk && ! prevLoopKey)
        {
            if (sh) stepDecay (0.1f);
            else if (pk) looper.armCue();             // hold Play, press Loop: wait for the first note
            else looper.pressLoop();
        }
        if (pk && ! prevPlayKey)
        {
            if (sh) stepDecay (-0.1f);
            else if (! lk) looper.pressPlay();
        }
        prevLoopKey = lk; prevPlayKey = pk;

        if (lk && pk && ! sh)                          // hold both for 2 seconds: erase
        {
            bothHeldSamples += numSamples;
            if (bothHeldSamples > (int) (2.0 * getSampleRate()) && ! eraseDone) { looper.eraseAll(); eraseDone = true; }
        }
        else { bothHeldSamples = 0; eraseDone = false; }
    }

    // Transport knob: looper speed while playing, manual scrub while paused
    const float loopSpeed = raw ("loopSpeed");
    const bool paused = looper.state() == chunky::dsp::Looper::Paused;
    if (paused && ! wasPaused) speedAtPause = lastLoopSpeed;
    const float scrubDelta = paused ? loopSpeed - lastLoopSpeed : 0.0f;
    lastLoopSpeed = loopSpeed;
    wasPaused = paused;

    // Multi-FX chain (pre- or post-looper), looper, then the master compressor
    chunky::dsp::FxParams fp;
    fp.delayAmount = raw ("delaySend"); fp.delayTime = raw ("delayTime");
    fp.tapeDrive = raw ("tapeDrive");   fp.wowFlutter = raw ("wowFlutter");
    fp.filter = raw ("filter");         fp.resonance = raw ("resonance");
    const bool fxPost = raw ("fxPost") >= 0.5f;
    if (! fxPost) fx.process (L, R, numSamples, fp);
    looper.process (L, R, numSamples, loopSpeed, raw ("loopDecay"), scrubDelta);
    if (fxPost) fx.process (L, R, numSamples, fp);
    if (looper.needsSpeedRestore())                // leaving pause: put the transport back where it was
        if (auto* prm = apvts.getParameter ("loopSpeed")) { prm->setValueNotifyingHost (prm->convertTo0to1 (speedAtPause)); lastLoopSpeed = speedAtPause; }
    looperState = (int) looper.state(); looperPos = looper.position();
    masterComp.process (L, R, numSamples, raw ("comp"));

    if (haveInput && route == 0 && recMode)
        for (int ch = 0; ch < 2; ++ch) buffer.addFrom (ch, 0, inputCopy, ch, 0, numSamples, inG);
    buffer.applyGain (raw ("master"));

    if (recorder.isRecording())
    {
        bool full;
        if (raw ("resample") >= 0.5f) full = recorder.push (L, R, numSamples);
        else if (inputCopy.getNumSamples() >= numSamples)
        {
            inputCopy.applyGain (raw ("inGain"));
            full = recorder.push (inputCopy.getReadPointer (0), inputCopy.getReadPointer (1), numSamples);
        }
        else full = false;
        if (full) { autoStopped = true; takeReady = true; wasRecording = false; triggerAsyncUpdate(); }
    }
}

void ChunkyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.appendChild (midiLearn.toValueTree(), nullptr);

    juce::ValueTree slotsTree ("SLOTS");
    for (int e = 0; e < SlotStore::numEngines; ++e)
        for (int b = 0; b < SlotStore::numBanks; ++b)
            for (int s = 0; s < SlotStore::numSlots; ++s)
            {
                const auto f = slotFiles[e][b][s];
                if (f == juce::File()) continue;
                const auto c = store.at (e, b, s).settings.load();
                juce::ValueTree t ("SLOT");
                t.setProperty ("e", e, nullptr); t.setProperty ("b", b, nullptr); t.setProperty ("s", s, nullptr);
                t.setProperty ("path", f.getFullPathName(), nullptr);
                t.setProperty ("speed", c.speed, nullptr); t.setProperty ("volume", c.volume, nullptr);
                t.setProperty ("pan", c.pan, nullptr);     t.setProperty ("start", c.start, nullptr);
                t.setProperty ("end", c.end, nullptr);     t.setProperty ("attack", c.attack, nullptr);
                t.setProperty ("decay", c.decay, nullptr); t.setProperty ("loop", c.loop, nullptr);
                t.setProperty ("sustain", c.sustain, nullptr);
                slotsTree.appendChild (t, nullptr);
            }
    state.appendChild (slotsTree, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ChunkyProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);

    if (auto map = state.getChildWithName ("MIDIMAP"); map.isValid())
    {
        midiLearn.fromValueTree (map);
        state.removeChild (map, nullptr);
    }
    if (auto st = state.getChildWithName ("SLOTS"); st.isValid())
    {
        for (auto t : st)
        {
            const int e = t["e"], b = t["b"], s = t["s"];
            const juce::File f (t["path"].toString());
            if (! f.existsAsFile()) continue;
            std::unique_ptr<juce::AudioFormatReader> reader (audioFormats.createReaderFor (f));
            if (reader == nullptr) continue;
            juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
            reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);
            auto d = std::make_shared<chunky::dsp::SampleData>();
            d->sampleRate = reader->sampleRate;
            const int rch = buf.getNumChannels() > 1 ? 1 : 0;
            d->left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
            d->right.assign (buf.getReadPointer (rch), buf.getReadPointer (rch) + buf.getNumSamples());
            store.setSample (e, b, s, d);
            slotFiles[e][b][s] = f;
            chunky::dsp::SlotSettings c;
            c.speed = t["speed"]; c.volume = t["volume"]; c.pan = t["pan"]; c.start = t["start"]; c.end = t["end"];
            c.attack = t["attack"]; c.decay = t["decay"]; c.loop = t["loop"]; c.sustain = t["sustain"];
            store.at (e, b, s).settings.store (c);
        }
        state.removeChild (st, nullptr);
    }
    apvts.replaceState (state);
    setParam ("record", 0.0f);               // never resume recording on load
    loadPending = true; lastSelKey = -1;     // re-sync the controls with the restored selection
    triggerAsyncUpdate();
}

juce::AudioProcessorEditor* ChunkyProcessor::createEditor() { return new ChunkyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChunkyProcessor(); }
