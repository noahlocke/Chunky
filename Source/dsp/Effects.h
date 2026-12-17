#pragma once
// Chunky's multi-FX chain (plain C++, no JUCE): delay+reverb -> tape -> morphing filter,
// followed by a master compressor. All effects are bypassed at their neutral setting.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace chunky::dsp
{
constexpr float kPi = 3.14159265358979f;

inline float smoothStep (float cur, float target, float coeff) { return cur + (target - cur) * coeff; }

/** Delay line with linear interpolated fractional read. */
class DelayLine
{
public:
    void prepare (size_t maxSamples) { buf.assign (maxSamples + 4, 0.0f); pos = 0; }
    void write (float x) { buf[pos] = x; pos = (pos + 1) % buf.size(); }
    /** delay in samples (>= 0) counted back from the most recently written sample */
    float read (float delay) const
    {
        const float d = std::clamp (delay, 0.0f, (float) (buf.size() - 3));
        const float rp = (float) pos - 1.0f - d;
        const float p = rp < 0 ? rp + (float) buf.size() : rp;
        const size_t i0 = (size_t) p % buf.size(), i1 = (i0 + 1) % buf.size();
        const float f = p - std::floor (p);
        return buf[i0] + (buf[i1] - buf[i0]) * f;
    }
private:
    std::vector<float> buf;
    size_t pos = 0;
};

/** Freeverb-style reverb (8 combs + 4 allpasses per channel), written from the public algorithm description. */
class Reverb
{
public:
    void prepare (double sr)
    {
        static const int combTune[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apTune[4] = { 556, 441, 341, 225 };
        const double sc = sr / 44100.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < 8; ++i) { combs[ch][i].init ((size_t) ((combTune[i] + ch * 23) * sc)); }
            for (int i = 0; i < 4; ++i) { aps[ch][i].init ((size_t) ((apTune[i] + ch * 23) * sc)); }
        }
    }
    void process (float inL, float inR, float& outL, float& outR)
    {
        const float in = (inL + inR) * 0.015f;
        float l = 0, r = 0;
        for (int i = 0; i < 8; ++i) { l += combs[0][i].process (in, feedback, damp); r += combs[1][i].process (in, feedback, damp); }
        for (int i = 0; i < 4; ++i) { l = aps[0][i].process (l); r = aps[1][i].process (r); }
        outL = l; outR = r;
    }
private:
    struct Comb
    {
        std::vector<float> b; size_t i = 0; float store = 0;
        void init (size_t n) { b.assign (std::max<size_t> (n, 1), 0.0f); i = 0; store = 0; }
        float process (float in, float fb, float d)
        {
            const float out = b[i];
            store = out * (1.0f - d) + store * d;
            b[i] = in + store * fb;
            if (++i >= b.size()) i = 0;
            return out;
        }
    };
    struct Allpass
    {
        std::vector<float> b; size_t i = 0;
        void init (size_t n) { b.assign (std::max<size_t> (n, 1), 0.0f); i = 0; }
        float process (float in)
        {
            const float bo = b[i];
            const float out = -in + bo;
            b[i] = in + bo * 0.5f;
            if (++i >= b.size()) i = 0;
            return out;
        }
    };
    Comb combs[2][8]; Allpass aps[2][4];
    float feedback = 0.84f, damp = 0.25f;
};

/** Stereo delay (time 0..1 -> ~40 ms..1.1 s) + reverb on one amount control. */
class DelayReverb
{
public:
    void prepare (double sr)
    {
        rate = sr;
        dl.prepare ((size_t) (sr * 1.6)); dr.prepare ((size_t) (sr * 1.6));
        reverb.prepare (sr);
        timeSmooth = timeToSamples (0.4f);
    }
    float timeToSamples (float t) const { return (float) (rate * (0.04 * std::pow (27.0, (double) t))); }

    void process (float* L, float* R, int n, float amount, float time)
    {
        if (amount < 0.002f && amountSmooth < 0.002f) return;
        const float tgt = timeToSamples (time);
        for (int i = 0; i < n; ++i)
        {
            amountSmooth = smoothStep (amountSmooth, amount, 0.002f);
            timeSmooth = smoothStep (timeSmooth, tgt, 0.0005f);
            const float inL = L[i], inR = R[i];
            const float tapL = dl.read (timeSmooth), tapR = dr.read (timeSmooth * 1.13f);
            lpL = tapL * 0.7f + lpL * 0.3f; lpR = tapR * 0.7f + lpR * 0.3f;        // darker repeats
            dl.write (inL + lpR * 0.45f);                                           // ping-pong feedback
            dr.write (inR + lpL * 0.45f);
            float vl, vr;
            reverb.process (inL + tapL * 0.5f, inR + tapR * 0.5f, vl, vr);
            L[i] = inL + amountSmooth * (tapL * 0.8f + vl * 1.2f);
            R[i] = inR + amountSmooth * (tapR * 0.8f + vr * 1.2f);
        }
    }
private:
    double rate = 48000.0;
    DelayLine dl, dr; Reverb reverb;
    float amountSmooth = 0, timeSmooth = 0, lpL = 0, lpR = 0;
};

/** Tape: saturation/drive plus wow & flutter pitch modulation. */
class Tape
{
public:
    void prepare (double sr)
    {
        rate = sr;
        wl.prepare ((size_t) (sr * 0.03)); wr.prepare ((size_t) (sr * 0.03));
        phaseA = 0; phaseB = 0; drift = 0; seed = 12345;
    }
    void process (float* L, float* R, int n, float drive, float wow)
    {
        const bool doDrive = drive > 0.002f || driveSmooth > 0.002f;
        const bool doWow = wow > 0.002f || wowSmooth > 0.002f;
        if (! doDrive && ! doWow) return;
        const float maxDelay = (float) (rate * 0.006);      // 6 ms swing at full depth
        for (int i = 0; i < n; ++i)
        {
            driveSmooth = smoothStep (driveSmooth, drive, 0.002f);
            wowSmooth = smoothStep (wowSmooth, wow, 0.002f);
            float l = L[i], r = R[i];
            if (doDrive)
            {
                const float g = 1.0f + driveSmooth * 9.0f;
                const float comp = 1.0f + driveSmooth * 0.5f;
                l = std::tanh (l * g) / g * comp * (0.5f + 0.5f * g / std::max (1.0f, g * 0.5f));
                r = std::tanh (r * g) / g * comp * (0.5f + 0.5f * g / std::max (1.0f, g * 0.5f));
            }
            if (doWow)
            {
                phaseA += 0.7f / (float) rate; if (phaseA > 1) phaseA -= 1;     // wow, ~0.7 Hz
                phaseB += 6.5f / (float) rate; if (phaseB > 1) phaseB -= 1;     // flutter, ~6.5 Hz
                seed = seed * 1664525u + 1013904223u;
                drift = smoothStep (drift, ((float) (seed >> 8) / 8388608.0f) - 1.0f, 0.0004f);
                const float m = 0.5f + 0.5f * (0.65f * std::sin (2 * kPi * phaseA) + 0.25f * std::sin (2 * kPi * phaseB) + 0.6f * drift);
                const float d = wowSmooth * maxDelay * std::clamp (m, 0.0f, 1.0f);
                wl.write (l); wr.write (r);
                l = wl.read (d); r = wr.read (d);
            }
            L[i] = l; R[i] = r;
        }
    }
private:
    double rate = 48000.0;
    DelayLine wl, wr;
    float phaseA = 0, phaseB = 0, drift = 0, driveSmooth = 0, wowSmooth = 0;
    unsigned seed = 1;
};

/** One knob: counter-clockwise = low-pass, noon = open, clockwise = high-pass. Resonance sets Q. */
class MorphFilter
{
public:
    void prepare (double sr) { rate = sr; reset(); }
    void reset() { for (auto& c : ic) { c[0] = c[1] = 0; } }
    void process (float* L, float* R, int n, float pos, float res)
    {
        if (std::abs (pos) < 0.015f) { reset(); smoothPos = 0.0f; return; }
        for (int i = 0; i < n; ++i)
        {
            smoothPos = smoothStep (smoothPos, pos, 0.004f);
            smoothRes = smoothStep (smoothRes, res, 0.004f);
            const bool lp = smoothPos < 0;
            const float a = std::abs (smoothPos);
            const float fc = lp ? 20000.0f * std::pow (80.0f / 20000.0f, a) : 20.0f * std::pow (8000.0f / 20.0f, a);
            const float g = std::tan (kPi * std::min (fc, (float) rate * 0.45f) / (float) rate);
            const float k = 1.0f / (0.6f + smoothRes * 11.0f);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            float* io[2] = { L, R };
            for (int ch = 0; ch < 2; ++ch)
            {
                const float v0 = io[ch][i];
                const float v3 = v0 - ic[ch][1];
                const float v1 = a1 * ic[ch][0] + a2 * v3;
                const float v2 = ic[ch][1] + a2 * ic[ch][0] + a3 * v3;
                ic[ch][0] = 2 * v1 - ic[ch][0];
                ic[ch][1] = 2 * v2 - ic[ch][1];
                io[ch][i] = lp ? v2 : (v0 - k * v1 - v2);
            }
        }
    }
private:
    double rate = 48000.0;
    float ic[2][2] {};
    float smoothPos = 0, smoothRes = 0;
};

/** Feed-forward master compressor with one amount control (threshold, ratio and makeup move together). */
class Compressor
{
public:
    void prepare (double sr) { rate = sr; env = 0; gain = 1; }
    void process (float* L, float* R, int n, float amount)
    {
        if (amount < 0.002f) { gain = 1; return; }
        const float thrDb = -amount * 30.0f, ratio = 1.5f + amount * 6.0f, makeupDb = amount * 10.0f;
        const float atk = std::exp (-1.0f / (0.008f * (float) rate)), rel = std::exp (-1.0f / (0.15f * (float) rate));
        const float makeup = std::pow (10.0f, makeupDb / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            const float lvl = std::max (std::abs (L[i]), std::abs (R[i]));
            env = lvl > env ? atk * env + (1 - atk) * lvl : rel * env + (1 - rel) * lvl;
            const float db = 20.0f * std::log10 (std::max (env, 1e-6f));
            const float over = std::max (0.0f, db - thrDb);
            const float target = std::pow (10.0f, -(over * (1.0f - 1.0f / ratio)) / 20.0f);
            gain = smoothStep (gain, target, 0.01f);
            L[i] *= gain * makeup; R[i] *= gain * makeup;
        }
    }
private:
    double rate = 48000.0;
    float env = 0, gain = 1;
};

struct FxParams { float delayAmount = 0, delayTime = 0.4f, tapeDrive = 0, wowFlutter = 0, filter = 0, resonance = 0.1f; };

class FxChain
{
public:
    void prepare (double sr) { delay.prepare (sr); tape.prepare (sr); filter.prepare (sr); }
    void process (float* L, float* R, int n, const FxParams& p)
    {
        delay.process (L, R, n, p.delayAmount, p.delayTime);
        tape.process (L, R, n, p.tapeDrive, p.wowFlutter);
        filter.process (L, R, n, p.filter, p.resonance);
    }
private:
    DelayReverb delay; Tape tape; MorphFilter filter;
};
}
