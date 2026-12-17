#pragma once
// Plain C++ sampler engine (no JUCE dependency) so it can be unit tested.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace chunky::dsp
{
struct SampleData
{
    std::vector<float> left, right;   // equal length
    double sampleRate = 48000.0;
    size_t size() const { return left.size(); }
};

struct SamplerParams
{
    float speed = 1.0f;       // negative = reverse
    float pitchSemis = 0.0f;
    float volume = 0.8f;
    float pan = 0.0f;         // -1..1
    float start = 0.0f;       // 0..1 of sample
    float end = 1.0f;
    float attack = 0.0f;      // 0..1 (squared -> up to 2 s)
    float release = 0.2f;     // 0..1 (squared -> up to 4 s)
    bool loop = false;
    bool sustain = true;      // hold until note-off; false = play region once
    bool padMode = false;     // one-shot at fixed pitch (note ignored), note-off ignored
    int rootNote = 60;
};

class Sampler
{
public:
    static constexpr int numVoices = 7;

    void prepare (double sr) { hostRate = sr; reset(); }
    void reset() { for (auto& v : voices) v = {}; counter = 0; }
    void setSample (const SampleData* s) noexcept { sample = s; }

    void noteOn (int note, float velocity)
    {
        if (sample == nullptr || sample->size() < 4) return;
        Voice* v = nullptr;
        for (auto& c : voices) if (c.stage == Idle) { v = &c; break; }
        if (v == nullptr)   // steal the oldest
            v = &*std::min_element (voices.begin(), voices.end(),
                                    [] (const Voice& a, const Voice& b) { return a.age < b.age; });
        *v = {};
        v->note = note;
        v->velocity = velocity;
        v->stage = Attack;
        v->age = ++counter;
        v->needsInit = true;
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.stage != Idle && v.stage != Release && v.note == note && ! v.noteOffIgnored)
                v.releaseRequested = true;
    }

    void allNotesOff() { for (auto& v : voices) if (v.stage != Idle) v.releaseRequested = true; }

    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.stage != Idle; return n; }

    /** Adds into out (stereo). */
    void render (const SamplerParams& p, float* outL, float* outR, int numSamples)
    {
        if (sample == nullptr) return;
        const double n = (double) sample->size();
        double s0 = std::clamp ((double) p.start, 0.0, 1.0) * n;
        double s1 = std::clamp ((double) p.end,   0.0, 1.0) * n;
        if (s1 < s0) std::swap (s0, s1);
        if (s1 - s0 < 2.0) return;

        const double rateRatio = sample->sampleRate / hostRate;
        const bool reverse = p.speed < 0.0f;
        const float spd = std::max (std::fabs (p.speed), 0.001f);
        const float angle = (std::clamp (p.pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;   // 0..pi/2
        const float gL = std::cos (angle) * p.volume * 1.4142f;
        const float gR = std::sin (angle) * p.volume * 1.4142f;
        const float atkSec = p.attack * p.attack * 2.0f;
        const float relSec = p.release * p.release * 4.0f;
        const float atkInc = atkSec > 0.0005f ? (float) (1.0 / (atkSec * hostRate)) : 1.0f;
        const float relDec = relSec > 0.0005f ? (float) (1.0 / (relSec * hostRate)) : 1.0f;

        for (auto& v : voices)
        {
            if (v.stage == Idle) continue;
            if (v.needsInit) { v.pos = reverse ? s1 - 1.0 : s0; v.needsInit = false; v.noteOffIgnored = ! p.sustain || p.padMode; }
            if (v.releaseRequested && ! v.noteOffIgnored && v.stage != Release) v.stage = Release;
            v.releaseRequested = false;

            const double ratio = spd * std::pow (2.0, ((p.padMode ? 0 : v.note - p.rootNote) + p.pitchSemis) / 12.0) * rateRatio;
            const double step = reverse ? -ratio : ratio;

            for (int i = 0; i < numSamples; ++i)
            {
                if (v.stage == Attack) { v.env += atkInc; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = Sustain; } }
                else if (v.stage == Release) { v.env -= relDec; if (v.env <= 0.0f) { v.stage = Idle; break; } }

                const float l = hermite (sample->left,  v.pos, s0, s1, p.loop);
                const float r = hermite (sample->right, v.pos, s0, s1, p.loop);
                const float g = v.env * v.velocity;
                outL[i] += l * g * gL;
                outR[i] += r * g * gR;

                v.pos += step;
                if (p.loop)
                {
                    const double len = s1 - s0;
                    while (v.pos >= s1) v.pos -= len;
                    while (v.pos < s0)  v.pos += len;
                }
                else if (v.pos >= s1 || v.pos < s0)
                {
                    if (v.stage != Release) v.stage = Release;
                    if (v.pos >= s1 + 2 || v.pos < s0 - 2) { v.stage = Idle; break; }
                    v.pos = std::clamp (v.pos, s0, s1 - 1.0);
                    v.env -= relDec * 4.0f;   // quick fade at the region edge
                    if (v.env <= 0.0f) { v.stage = Idle; break; }
                }
            }
        }
    }

private:
    enum Stage { Idle, Attack, Sustain, Release };
    struct Voice
    {
        Stage stage = Idle;
        int note = 0;
        float velocity = 1.0f, env = 0.0f;
        double pos = 0.0;
        uint64_t age = 0;
        bool needsInit = false, releaseRequested = false, noteOffIgnored = false;
    };

    static float hermite (const std::vector<float>& d, double pos, double s0, double s1, bool loop)
    {
        const auto n = (long) d.size();
        const long i = (long) std::floor (pos);
        const float f = (float) (pos - (double) i);
        auto at = [&] (long k) -> float
        {
            if (loop) { const long len = (long) (s1 - s0); if (len > 0) { while (k >= (long) s1) k -= len; while (k < (long) s0) k += len; } }
            return d[(size_t) std::clamp (k, 0L, n - 1)];
        };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c0 = y1, c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    const SampleData* sample = nullptr;
    double hostRate = 48000.0;
    uint64_t counter = 0;
    std::array<Voice, numVoices> voices {};
};
}
