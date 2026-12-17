#pragma once
// Plain C++ stereo recorder into a preallocated buffer. push() never allocates.
#include <algorithm>
#include <cstddef>
#include <vector>

namespace chunky::dsp
{
class Recorder
{
public:
    void prepare (double sampleRate, double maxSeconds)
    {
        rate = sampleRate;
        capacity = (size_t) (sampleRate * maxSeconds);
        left.assign (capacity, 0.0f);
        right.assign (capacity, 0.0f);
        recording = false; writePos = 0; finished = 0; hitLimit = false;
    }
    void start() noexcept { writePos = 0; finished = 0; hitLimit = false; recording = true; }
    /** Returns true if a take was finished by this call. */
    bool stop() noexcept { if (! recording) return false; recording = false; finished = writePos; return finished > 0; }
    bool isRecording() const noexcept { return recording; }
    bool hitLimitSinceStart() const noexcept { return hitLimit; }

    /** Returns true when the buffer filled up and recording stopped itself. */
    bool push (const float* l, const float* r, int n) noexcept
    {
        if (! recording) return false;
        const size_t room = capacity - writePos;
        const size_t take = std::min ((size_t) n, room);
        std::copy (l, l + take, left.begin()  + (std::ptrdiff_t) writePos);
        std::copy (r, r + take, right.begin() + (std::ptrdiff_t) writePos);
        writePos += take;
        if (writePos >= capacity) { recording = false; finished = writePos; hitLimit = true; return true; }
        return false;
    }

    size_t length() const noexcept { return finished; }
    const float* leftData()  const noexcept { return left.data(); }
    const float* rightData() const noexcept { return right.data(); }
    double sampleRate() const noexcept { return rate; }

private:
    std::vector<float> left, right;
    size_t capacity = 0, writePos = 0, finished = 0;
    double rate = 48000.0;
    bool recording = false, hitLimit = false;
};
}
