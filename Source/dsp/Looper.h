#pragma once
// Chunky's tape-style looper (plain C++, no JUCE). Clockless: the first Loop press starts recording,
// the second fixes the length and starts overdubbing. Playback is varispeed with an interpolated read
// head; overdubbing writes through an interpolating write head that moves with the read head.
#include <algorithm>
#include <cmath>
#include <vector>

namespace chunky::dsp
{
class Looper
{
public:
    enum State { Empty = 0, Armed, Recording, Overdub, Playing, Paused };

    void prepare (double sr, double maxSeconds)
    {
        rate = sr;
        cap = (size_t) (sr * maxSeconds);
        left.assign (cap + 4, 0.0f); right.assign (cap + 4, 0.0f);
        slewCoef = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));    // ~250 ms tape start/stop
        eraseAll();
    }

    // ---- commands (audio thread) ----
    void pressLoop()
    {
        switch (st)
        {
            case Empty:     beginRecording(); break;
            case Armed:     st = Empty; break;                       // cancel the cue
            case Recording: finishRecording (Overdub); break;
            case Overdub:   st = Playing; break;
            case Playing:
            case Paused:    resume(); st = Overdub; break;
            default: break;
        }
    }
    void pressPlay()
    {
        switch (st)
        {
            case Recording: finishRecording (Playing); break;
            case Overdub:   st = Playing; break;                     // stop overdubbing, keep playing
            case Playing:   st = Paused; pausedAt = true; break;
            case Paused:    resume(); st = Playing; break;
            default: break;
        }
    }
    void armCue() { if (st == Empty) st = Armed; }
    void noteTriggered() { if (st == Armed) beginRecording(); }
    void eraseAll() { st = Empty; len = 0; writePos = 0; pos = 0; curSpeed = 0; scrubTarget = 0; }

    State state() const noexcept { return st; }
    size_t length() const noexcept { return len; }
    float position() const noexcept { return len ? (float) (pos / (double) len) : 0.0f; }
    bool needsSpeedRestore() { const bool r = restoreSpeed; restoreSpeed = false; return r; }

    /** speed: playback speed (negative = reverse). scrubDelta: change of the transport control while paused. */
    void process (float* L, float* R, int n, float speed, float feedback, float scrubDelta)
    {
        if (st == Empty || st == Armed) return;
        if (st == Recording)
        {
            for (int i = 0; i < n; ++i)
            {
                if (writePos >= cap) { finishRecording (Playing); break; }
                left[writePos] = L[i]; right[writePos] = R[i]; ++writePos;
            }
            return;
        }

        const bool moving = st == Overdub || st == Playing;
        if (st == Paused) scrubTarget += (double) scrubDelta * (double) len * 0.25;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            double dpos;
            if (moving)
            {
                curSpeed += ((double) speed - curSpeed) * slewCoef;
                dpos = curSpeed;
            }
            else
            {
                curSpeed += (0.0 - curSpeed) * slewCoef;                          // tape winds down
                const double want = (scrubTarget - pos) * 0.01;                   // follow the scrub control
                dpos = std::fabs (curSpeed) > 0.02 ? curSpeed : want;
            }

            const long i0 = (long) std::floor (pos);
            const float f = (float) (pos - (double) i0);
            const long i1 = wrap (i0 + 1);
            const long a = wrap (i0);
            const float gain = moving ? 1.0f : std::min (1.0f, (float) std::fabs (dpos) * 4.0f);
            const float outL = (left[(size_t) a] + (left[(size_t) i1] - left[(size_t) a]) * f);
            const float outR = (right[(size_t) a] + (right[(size_t) i1] - right[(size_t) a]) * f);

            if (st == Overdub && std::fabs (dpos) > 0.05)
            {
                // decay existing material once per sample position passed, then add the live input
                long k = lastI0;
                int guard = 0;
                while (k != a && guard++ < 4) { k = wrap (k + (dpos >= 0 ? 1 : -1)); left[(size_t) k] *= feedback; right[(size_t) k] *= feedback; }
                lastI0 = a;
                left[(size_t) a]  += inL * (1.0f - f);  right[(size_t) a]  += inR * (1.0f - f);
                left[(size_t) i1] += inL * f;           right[(size_t) i1] += inR * f;
            }
            L[i] += outL * gain; R[i] += outR * gain;

            pos += dpos;
            if (! moving) scrubTarget = std::clamp (scrubTarget, pos - (double) len, pos + (double) len);
            while (pos >= (double) len) pos -= (double) len;
            while (pos < 0)             pos += (double) len;
        }
    }

private:
    long wrap (long k) const { const long l = (long) len; if (l <= 0) return 0; k %= l; return k < 0 ? k + l : k; }
    void beginRecording() { st = Recording; writePos = 0; len = 0; pos = 0; curSpeed = 0; }
    void finishRecording (State next)
    {
        len = writePos;
        if (len < 64) { eraseAll(); return; }
        pos = 0; lastI0 = 0; curSpeed = 1.0; scrubTarget = 0;
        st = next;
    }
    void resume() { if (pausedAt) { restoreSpeed = true; pausedAt = false; } scrubTarget = pos; }

    double rate = 48000.0;
    std::vector<float> left, right;
    size_t cap = 0, len = 0, writePos = 0;
    State st = Empty;
    double pos = 0, curSpeed = 0, scrubTarget = 0;
    long lastI0 = 0;
    float slewCoef = 0.001f;
    bool pausedAt = false, restoreSpeed = false;
};
}
