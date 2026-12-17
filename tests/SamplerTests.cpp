#include "dsp/Sampler.h"
#include "dsp/Recorder.h"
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
    Sampler s; s.prepare (sr); s.setSample (&sine);
    SamplerParams p; p.loop = true; p.volume = 1.0f; p.release = 0.0f; p.sustain = true;

    auto renderSecond = [&] (int note)
    {
        s.reset(); s.noteOn (note, 1.0f);
        std::vector<float> l (48000, 0.f), r (48000, 0.f);
        s.render (p, l.data(), r.data(), 48000);
        return l;
    };
    // root note -> 100 Hz ~ 100 crossings in 1 s; octave up -> ~200
    CHECK (std::abs (zeroCrossings (renderSecond (60)) - 100) <= 2);
    CHECK (std::abs (zeroCrossings (renderSecond (72)) - 200) <= 3);

    // polyphony: 8 notes -> 7 voices, oldest stolen
    s.reset();
    for (int i = 0; i < 8; ++i) s.noteOn (60 + i, 1.0f);
    CHECK (s.activeVoices() == 7);

    // note-off releases and goes idle
    s.reset(); s.noteOn (60, 1.0f); s.noteOff (60);
    std::vector<float> l (4800), r (4800);
    s.render (p, l.data(), r.data(), 4800);
    CHECK (s.activeVoices() == 0);

    // one-shot (no loop) ends at end of sample
    p.loop = false; p.release = 0.0f; p.sustain = true;
    s.reset(); s.noteOn (60, 1.0f);
    std::vector<float> l2 (48000 * 3), r2 (48000 * 3);
    s.render (p, l2.data(), r2.data(), 48000 * 3);
    CHECK (s.activeVoices() == 0);

    // reverse plays
    p.speed = -1.0f; p.loop = true;
    s.reset(); s.noteOn (60, 1.0f);
    std::vector<float> l3 (1000), r3 (1000);
    s.render (p, l3.data(), r3.data(), 1000);
    float peak = 0; for (auto x : l3) peak = std::max (peak, std::fabs (x));
    CHECK (peak > 0.5f);

    // pad mode: pitch ignores the key, note-off ignored
    p.speed = 1.0f; p.loop = true; p.padMode = true;
    CHECK (std::abs (zeroCrossings (renderSecond (60)) - zeroCrossings (renderSecond (72))) <= 2);
    s.reset(); s.noteOn (60, 1.0f); s.noteOff (60);
    { std::vector<float> a (480), b (480); s.render (p, a.data(), b.data(), 480); }
    CHECK (s.activeVoices() == 1);
    p.padMode = false;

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
