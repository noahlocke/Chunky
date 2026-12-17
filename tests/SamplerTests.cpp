#include "dsp/Sampler.h"
#include "dsp/Recorder.h"
#include "state/SlotStore.h"
#include "dsp/Effects.h"
#include "dsp/Looper.h"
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

    // FX chain
    {
        const int N = 48000;
        auto rms = [] (const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += x[i] * x[i]; return std::sqrt (e / (double) (b - a)); };
        auto finite = [] (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v) || std::fabs (v) > 20.0f) return false; return true; };

        // neutral settings leave the signal untouched
        { chunky::dsp::FxChain fx; fx.prepare (sr); std::vector<float> a (N), b (N);
          for (int i = 0; i < N; ++i) a[(size_t) i] = b[(size_t) i] = std::sin (0.05f * (float) i);
          auto ref = a; chunky::dsp::FxParams neutral; fx.process (a.data(), b.data(), N, neutral);
          CHECK (a == ref); }

        // delay: an impulse produces an echo after the delay time, finite output
        { chunky::dsp::DelayReverb d; d.prepare (sr); std::vector<float> a (N, 0.0f), b (N, 0.0f); a[0] = b[0] = 1.0f;
          d.process (a.data(), b.data(), N, 0.8f, 0.0f);   // ~40 ms
          CHECK (finite (a));
          CHECK (rms (a, (size_t) (0.035 * sr), (size_t) (0.06 * sr)) > rms (a, (size_t) (0.01 * sr), (size_t) (0.03 * sr))); }

        // low-pass (knob left) attenuates a high tone much more than a low tone; high-pass the opposite
        auto tone = [&] (float f) { std::vector<float> x (N); for (int i = 0; i < N; ++i) x[(size_t) i] = std::sin (2 * 3.14159265f * f * (float) i / 48000.0f); return x; };
        { chunky::dsp::MorphFilter lp; lp.prepare (sr); auto hi = tone (8000), lo = tone (100); auto hi2 = hi, lo2 = lo;
          lp.process (hi.data(), hi2.data(), N, -0.8f, 0.1f); chunky::dsp::MorphFilter lp2; lp2.prepare (sr); lp2.process (lo.data(), lo2.data(), N, -0.8f, 0.1f);
          CHECK (rms (hi, N / 2, N) < 0.2 * rms (lo, N / 2, N)); }
        { chunky::dsp::MorphFilter hp; hp.prepare (sr); auto hi = tone (8000), lo = tone (100); auto hi2 = hi, lo2 = lo;
          hp.process (lo.data(), lo2.data(), N, 0.8f, 0.1f); chunky::dsp::MorphFilter hp2; hp2.prepare (sr); hp2.process (hi.data(), hi2.data(), N, 0.8f, 0.1f);
          CHECK (rms (lo, N / 2, N) < 0.2 * rms (hi, N / 2, N)); }

        // tape: drive keeps output bounded; wow/flutter changes the signal but stays finite
        { chunky::dsp::Tape t; t.prepare (sr); auto a = tone (220), b = a; t.process (a.data(), b.data(), N, 1.0f, 1.0f);
          CHECK (finite (a)); CHECK (a != tone (220)); }

        // compressor: loud input is squashed relative to its input level
        { chunky::dsp::Compressor c; c.prepare (sr); auto a = tone (220), b = a; for (auto& v : a) v *= 0.9f; for (auto& v : b) v *= 0.9f;
          const double before = rms (a, N / 2, N); c.process (a.data(), b.data(), N, 0.6f); CHECK (rms (a, N / 2, N) < before * 1.4 && finite (a)); }
        { chunky::dsp::Compressor c; c.prepare (sr); auto a = tone (220), b = a; for (auto& v : a) v *= 0.9f; auto ref = a; for (auto& v : b) v *= 0.9f;
          c.process (a.data(), b.data(), N, 0.0f); CHECK (a == ref); }   // amount 0 = bypass
    }

    // Looper
    {
        using chunky::dsp::Looper;
        auto sineBlock = [&] (int n, int start) { std::vector<float> x ((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = 0.5f * std::sin (2 * 3.14159265f * 100.0f * (float) (start + i) / 48000.0f); return x; };
        auto make = [&] { auto* l = new Looper(); l->prepare (sr, 4.0); return std::unique_ptr<Looper> (l); };
        auto recordSecond = [&] (Looper& lp)
        {
            lp.pressLoop();                                        // Empty -> Recording
            auto in = sineBlock (48000, 0), r = in;
            lp.process (in.data(), r.data(), 48000, 1.0f, 1.0f, 0.0f);
            lp.pressLoop();                                        // Recording -> Overdub, length fixed
        };
        auto silent = [] (int n) { return std::vector<float> ((size_t) n, 0.0f); };

        { auto lp = make(); recordSecond (*lp);
          CHECK (lp->state() == Looper::Overdub && lp->length() == 48000);
          auto a = silent (48000), b = silent (48000);
          lp->process (a.data(), b.data(), 48000, 1.0f, 1.0f, 0.0f);
          CHECK (std::abs (zeroCrossings (a) - 100) <= 3);       // plays the recorded loop back at 1x

          auto c = silent (48000), d = silent (48000);           // 2x speed -> an octave up
          lp->process (c.data(), d.data(), 48000, 2.0f, 1.0f, 0.0f);
          for (int pass = 0; pass < 2; ++pass) { auto e = silent (48000), f = silent (48000); lp->process (e.data(), f.data(), 48000, 2.0f, 1.0f, 0.0f);
            if (pass == 1) CHECK (std::abs (zeroCrossings (e) - 200) <= 6); } }

        { auto lp = make(); recordSecond (*lp);                  // overdub decay: feedback 0.5 halves material every pass
          float first = 0, last = 0;
          for (int pass = 0; pass < 3; ++pass) { auto a = silent (48000), b = silent (48000);
            lp->process (a.data(), b.data(), 48000, 1.0f, 0.5f, 0.0f);
            float pk = 0; for (auto v : a) pk = std::max (pk, std::fabs (v)); if (pass == 0) first = pk; last = pk; }
          CHECK (first > 0.4f && last < first * 0.45f); }

        { auto lp = make(); recordSecond (*lp);                  // reverse playback produces sound too
          auto a = silent (4800), b = silent (4800); lp->process (a.data(), b.data(), 4800, -1.0f, 1.0f, 0.0f);
          float pk = 0; for (auto v : a) pk = std::max (pk, std::fabs (v)); CHECK (pk > 0.2f); }

        { auto lp = make(); recordSecond (*lp);                  // Overdub -> Playing -> Paused: output winds down to silence
          lp->pressPlay(); CHECK (lp->state() == Looper::Playing);
          lp->pressPlay(); CHECK (lp->state() == Looper::Paused);
          auto a = silent (48000 * 2), b = silent (48000 * 2); lp->process (a.data(), b.data(), 48000 * 2, 1.0f, 1.0f, 0.0f);
          float pk = 0; for (size_t i = 48000 * 2 - 2000; i < a.size(); ++i) pk = std::max (pk, std::fabs (a[i])); CHECK (pk < 0.05f);
          lp->pressPlay(); CHECK (lp->state() == Looper::Playing); }

        { auto lp = make(); recordSecond (*lp); lp->eraseAll(); CHECK (lp->state() == Looper::Empty && lp->length() == 0);
          lp->armCue(); CHECK (lp->state() == Looper::Armed);                 // record cue waits for the first note
          lp->noteTriggered(); CHECK (lp->state() == Looper::Recording); }
    }

    std::printf (failures ? "%d FAILURES\n" : "All Sampler tests passed\n", failures);
    return failures ? 1 : 0;
}
