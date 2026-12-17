#include "dsp/Sampler.h"
#include "dsp/Recorder.h"
#include "state/SlotStore.h"
#include <cstdio>
#include <cmath>

static int failures = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
using namespace chunky::dsp;

static SampleData makeSine (double sr, double freq, int n)
{
    SampleData s; s.sampleRate = sr; s.left.resize ((size_t) n); s.right.resize ((size_t) n);
    for (int i = 0; i < n; ++i) s.left[(size_t) i] = s.right[(size_t) i] = (float) std::sin (2.0 * 3.14159265358979 * freq * i / sr);
    return s;
}
static int zeroCrossings (const std::vector<float>& x)
{
    int c = 0; for (size_t i = 1; i < x.size(); ++i) if (x[i-1] < 0 && x[i] >= 0) ++c; return c;
}

int main()
{
    const double sr = 48000;
    auto sine = makeSine (sr, 100.0, 48000 * 2);   // 100 Hz, 2 s
    AtomicSlotSettings cfg;
    SlotSettings st; st.loop = true; st.volume = 1.0f; st.decay = 0.0f; st.sustain = true; cfg.store (st);
    Sampler s; s.prepare (sr);

    auto renderSecond = [&] (int note, bool fixed)
    {
        s.reset(); s.noteOn (note, 1.0f, &sine, &cfg, fixed);
        std::vector<float> l (48000, 0.f), r (48000, 0.f);
        s.render (l.data(), r.data(), 48000);
        return l;
    };
    // JAMMI: root key -> 100 Hz, octave up -> 200 Hz
    CHECK (std::abs (zeroCrossings (renderSecond (60, false)) - 100) <= 2);
    CHECK (std::abs (zeroCrossings (renderSecond (72, false)) - 200) <= 3);
    // CUBBI (fixed pitch): key does not change pitch
    CHECK (std::abs (zeroCrossings (renderSecond (72, true)) - 100) <= 2);

    // per-slot speed applies
    st.speed = 2.0f; cfg.store (st);
    CHECK (std::abs (zeroCrossings (renderSecond (60, false)) - 200) <= 3);
    st.speed = 1.0f; cfg.store (st);

    // polyphony: 8 notes -> 7 voices, oldest stolen
    s.reset();
    for (int i = 0; i < 8; ++i) s.noteOn (60 + i, 1.0f, &sine, &cfg, false);
    CHECK (s.activeVoices() == 7);

    // note-off releases (key hold on)
    s.reset(); s.noteOn (60, 1.0f, &sine, &cfg, false); s.noteOff (60);
    std::vector<float> l (4800), r (4800);
    s.render (l.data(), r.data(), 4800);
    CHECK (s.activeVoices() == 0);

    // key hold OFF: note-off ignored, voice decays on its own
    st.sustain = false; st.decay = 0.2f; cfg.store (st);
    s.reset(); s.noteOn (60, 1.0f, &sine, &cfg, false); s.noteOff (60);
    { std::vector<float> a (480), b (480); s.render (a.data(), b.data(), 480); }
    CHECK (s.activeVoices() == 1);                 // still sounding right after note-off
    { std::vector<float> a (48000), b (48000); s.render (a.data(), b.data(), 48000); }
    CHECK (s.activeVoices() == 0);                 // decayed away by itself (0.2^2*4 = 0.16 s)
    st.sustain = true; st.decay = 0.0f; cfg.store (st);

    // loop off: plays once and ends
    st.loop = false; cfg.store (st);
    s.reset(); s.noteOn (60, 1.0f, &sine, &cfg, false);
    std::vector<float> l2 (48000 * 3), r2 (48000 * 3);
    s.render (l2.data(), r2.data(), 48000 * 3);
    CHECK (s.activeVoices() == 0);
    st.loop = true;

    // reverse plays
    st.speed = -1.0f; cfg.store (st);
    s.reset(); s.noteOn (60, 1.0f, &sine, &cfg, false);
    std::vector<float> l3 (1000), r3 (1000);
    s.render (l3.data(), r3.data(), 1000);
    float peak = 0; for (auto x : l3) peak = std::max (peak, std::fabs (x));
    CHECK (peak > 0.5f);

    // two slots keep separate settings (volume differs)
    AtomicSlotSettings quiet; auto q = SlotSettings{}; q.volume = 0.25f; q.decay = 0.0f; quiet.store (q);
    auto loud = SlotSettings{}; loud.volume = 1.0f; loud.decay = 0.0f; cfg.store (loud);
    auto peakOf = [&] (const AtomicSlotSettings* c) {
        s.reset(); s.noteOn (60, 1.0f, &sine, c, false);
        std::vector<float> a (2000), b (2000); s.render (a.data(), b.data(), 2000);
        float pk = 0; for (auto x : a) pk = std::max (pk, std::fabs (x)); return pk; };
    CHECK (peakOf (&quiet) < peakOf (&cfg) * 0.5f);

    // slot store: engines/banks/slots are independent, slot 14 is the shared buffer
    chunky::SlotStore store;
    store.setSample (0, 1, 3, std::make_shared<SampleData> (makeSine (sr, 100, 100)));
    CHECK (store.hasSample (0, 1, 3) && ! store.hasSample (1, 1, 3) && ! store.hasSample (0, 2, 3));
    store.setSample (1, 4, chunky::SlotStore::bufferSlot, std::make_shared<SampleData> (makeSine (sr, 100, 100)));
    CHECK (store.hasSample (0, 0, chunky::SlotStore::bufferSlot));    // same buffer from any engine/bank
    store.erase (0, 1, 3);
    CHECK (! store.hasSample (0, 1, 3));

    // recorder
    chunky::dsp::Recorder rec; rec.prepare (1000.0, 1.0);   // 1000-frame capacity
    std::vector<float> in (300, 0.5f);
    rec.start(); rec.push (in.data(), in.data(), 300); CHECK (rec.stop() && rec.length() == 300);
    rec.start(); bool full = false;
    for (int i = 0; i < 5; ++i) full = rec.push (in.data(), in.data(), 300) || full;
    CHECK (full && rec.length() == 1000 && ! rec.isRecording() && rec.hitLimitSinceStart());
    CHECK (rec.leftData()[999] == 0.5f);

    std::printf (failures ? "%d FAILURES\n" : "All Sampler tests passed\n", failures);
    return failures ? 1 : 0;
}
