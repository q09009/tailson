// SPDX-License-Identifier: GPLv3-or-later
#pragma once
#include <algorithm>
#include <cstdint>

namespace tailsoncale {

// One instance per sender. Only the audio callback updates the sample count.
struct SilenceGate
{
    bool pause (bool enabled, float peak, int frames, double rate) noexcept
    {
        if (! enabled || peak > 0.0000001f || rate <= 0)
        {
            quiet = 0;
            return false;
        }
        const auto hold = (int64_t) (rate * 2.0);
        const bool paused = quiet >= hold;
        quiet = std::min (hold, quiet + frames);
        return paused;
    }
    int64_t quiet = 0;
};

struct DeviceMix
{
    float gain = 1.0f;
    bool muted = false;
};

inline double kilobitsPerSecond (int64_t previous, int64_t current, double elapsedMs)
{
    return elapsedMs > 0 && current >= previous ? (current - previous) * 8.0 / elapsedMs : 0.0;
}
} // namespace tailsoncale
