// Frame statistics over present timestamps (FPS, frame time, 1% / 0.1% lows), kept separate
// from the PresentMon plumbing so it can be unit tested.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>

namespace fps {

// Present timestamps (QPC ticks, oldest first) per swap chain of the tracked process.
using ChainHistory = std::unordered_map<uint64_t, std::deque<uint64_t>>;

struct FrameStats {
    float fps         = 0.0f;  // presents per second over the FPS window (normally 1 s)
    float frameTimeMs = 0.0f;  // mean frame time over the most recent frames (recent window)
    float low1Fps     = 0.0f;  // 1% low: 1000 / 99th-percentile frame time of the whole history
    float low01Fps    = 0.0f;  // 0.1% low: 1000 / 99.9th-percentile frame time of the whole history
    int   samples     = 0;     // frame times the lows are based on
};

// Drops timestamps more than keepTicks older than each chain's newest one, and removes chains
// whose newest present is more than keepTicks older than the newest present of any chain
// (a launcher or tool window that stopped presenting).
void TrimChains(ChainHistory& chains, uint64_t keepTicks);

// The swap chain with the most presents in the last windowTicks (relative to the newest
// present of any chain). Games may own several swap chains (launcher UI, tool windows); the
// busiest one is the game view. nullptr if there are no presents.
const std::deque<uint64_t>* BusiestChain(const ChainHistory& chains, uint64_t windowTicks);

// Statistics of one swap chain's history:
//   fps         - presents in the last fpsWindowTicks (ending at the newest present), per second
//   frameTimeMs - mean present-to-present time of frames in the last recentTicks
//   low1Fps / low01Fps - from the 99th / 99.9th percentile of every frame time in `times`
//                (the definition PresentMon and CapFrameX use for "P1" / "P0.1")
FrameStats ComputeFrameStats(const std::deque<uint64_t>& times, uint64_t fpsWindowTicks,
                             uint64_t recentTicks, double ticksPerSecond);

// Frame time (ms) at the given percentile (0..100) of `frameTimesMs`; reorders the vector.
// 0 for an empty vector.
float FrameTimePercentile(std::vector<float>& frameTimesMs, double percentile);

// The last maxCount frame times of `times` in ms, oldest first (for the frame time graph).
void RecentFrameTimesMs(const std::deque<uint64_t>& times, size_t maxCount, double ticksPerSecond,
                        std::vector<float>& out);

} // namespace fps
