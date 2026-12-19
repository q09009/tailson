// SPDX-License-Identifier: GPLv3-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tailsoncale {

struct DelaySample
{
    double time = 0, rtt = 0, offset = 0;
    double capture = 0, codec = 0, network = 0, buffer = 0, output = 0;
    int64_t losses = 0;
    double total() const { return capture + codec + network + buffer + output; }
};

struct DelaySummary
{
    std::array<DelaySample, 64> samples {};
    int count = 0;
    double low = 0, mean = 0, high = 0, jitter = 0;
    bool interrupted = false;
    const DelaySample& latest() const { return samples[(size_t) std::max (0, count - 1)]; }
    bool current (double now) const { return count > 0 && now - latest().time < 6000; }
};

struct DelayHistory
{
    // t2-t1 and t3-t4 are signed differences between remote and local clocks.
    // Estimate offset from the lowest RTT exchange in the recent window.
    void push (DelaySample s, double forward, double reverse)
    {
        s.rtt = forward - reverse;
        if (! std::isfinite (s.rtt) || s.rtt < 0 || s.rtt > 5000) return;
        for (double stage : {s.capture, s.codec, s.buffer, s.output})
            if (! std::isfinite (stage) || stage < 0 || stage > 5000) return;
        const double offset = (forward + reverse) * 0.5;
        if (s.time - bestTime > 15000 || s.rtt <= bestRtt || std::abs (offset - bestOffset) > s.rtt * 0.5)
        {
            bestRtt = s.rtt;
            bestTime = s.time;
            bestOffset = offset;
        }
        s.offset = bestOffset;
        s.network = std::clamp (outgoing ? forward - bestOffset : bestOffset - reverse, 0.0, s.rtt);
        points[next] = s;
        next = (next + 1) % points.size();
        used = std::min (used + 1, points.size());
    }

    DelaySummary summary (double now) const
    {
        DelaySummary result;
        for (size_t i = 0; i < used; ++i)
        {
            const auto& p = points[(next + points.size() - used + i) % points.size()];
            if (now - p.time >= 60000) continue;
            if (result.count > 0)
            {
                const auto& prev = result.latest();
                result.jitter += std::abs (p.rtt - prev.rtt);
                result.interrupted |= p.losses > prev.losses || p.time - prev.time > 5000;
            }
            result.samples[(size_t) result.count++] = p;
            result.low = result.count == 1 ? p.total() : std::min (result.low, p.total());
            result.high = std::max (result.high, p.total());
            result.mean += p.total();
        }
        result.mean /= std::max (1, result.count);
        result.jitter /= std::max (1, result.count - 1);
        return result;
    }
    bool outgoing = false;
private:
    std::array<DelaySample, 64> points {};
    size_t next = 0, used = 0;
    double bestOffset = 0, bestRtt = 1.e9, bestTime = 0;
};

// Dedicated mono AOO loop. All timing is in the initiating callback's clock.
// No microphone, playback mix or allocation in this path.
struct AudioProbe
{
    void reset (int rate)
    {
        *this = {};
        hz = rate;
        wait = rate;
    }
    void process (float* samples, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float input = samples[i];
            samples[i] = 0;
            if (done || hz <= 0) continue;
            if (wait > 0) { --wait; continue; }
            if (elapsed > hz / 200 && std::abs (input) > 0.08f)
            {
                total += 1000.0 * elapsed / hz;
                done = ++count == 3;
                wait = hz / 4;
                elapsed = 0;
                continue;
            }
            if (elapsed >= 3 * hz) { done = true; continue; }
            if (elapsed < hz / 100)
                samples[i] = 0.5f * (float) std::sin (6283.18530718 * elapsed / hz);
            ++elapsed;
        }
    }
    int hz = 0, wait = 0, elapsed = 0, count = 0;
    bool done = false;
    double total = 0;
};

} // namespace tailsoncale
