#include "fps/frame_window.h"

#include <algorithm>
#include <cmath>

namespace fps {

void TrimChains(ChainHistory& chains, uint64_t keepTicks)
{
    uint64_t globalNewest = 0;
    for (const auto& [id, times] : chains)
        if (!times.empty() && times.back() > globalNewest) globalNewest = times.back();

    for (auto it = chains.begin(); it != chains.end();) {
        auto& times = it->second;
        if (times.empty() || globalNewest - times.back() > keepTicks) {
            it = chains.erase(it);
            continue;
        }
        const uint64_t newest = times.back();
        while (newest - times.front() > keepTicks) times.pop_front();
        ++it;
    }
}

// Presents in (newest - windowTicks .. newest], counted from the back.
static size_t CountSince(const std::deque<uint64_t>& times, uint64_t since)
{
    size_t n = 0;
    for (auto it = times.rbegin(); it != times.rend() && *it >= since; ++it) n++;
    return n;
}

const std::deque<uint64_t>* BusiestChain(const ChainHistory& chains, uint64_t windowTicks)
{
    uint64_t globalNewest = 0;
    for (const auto& [id, times] : chains)
        if (!times.empty() && times.back() > globalNewest) globalNewest = times.back();
    const uint64_t since = globalNewest > windowTicks ? globalNewest - windowTicks : 0;

    const std::deque<uint64_t>* best = nullptr;
    size_t bestCount = 0;
    for (const auto& [id, times] : chains) {
        const size_t n = CountSince(times, since);
        if (n > bestCount) {
            best = &times;
            bestCount = n;
        }
    }
    return best;
}

float FrameTimePercentile(std::vector<float>& frameTimesMs, double percentile)
{
    if (frameTimesMs.empty()) return 0.0f;
    // Nearest-rank: the smallest value with at least `percentile` % of samples at or below it.
    const double rank = std::ceil(percentile / 100.0 * (double)frameTimesMs.size());
    size_t idx = rank < 1.0 ? 0 : (size_t)rank - 1;
    if (idx >= frameTimesMs.size()) idx = frameTimesMs.size() - 1;
    std::nth_element(frameTimesMs.begin(), frameTimesMs.begin() + (ptrdiff_t)idx, frameTimesMs.end());
    return frameTimesMs[idx];
}

FrameStats ComputeFrameStats(const std::deque<uint64_t>& times, uint64_t fpsWindowTicks,
                             uint64_t recentTicks, double ticksPerSecond)
{
    FrameStats s;
    if (times.size() < 2 || ticksPerSecond <= 0.0) return s;
    const uint64_t newest = times.back();
    const double msPerTick = 1000.0 / ticksPerSecond;

    // FPS over the window ending at the newest present.
    {
        const uint64_t since = newest > fpsWindowTicks ? newest - fpsWindowTicks : 0;
        const size_t n = CountSince(times, since);
        if (n >= 2) {
            const uint64_t first = times[times.size() - n];
            const double span = (double)(newest - first) / ticksPerSecond;
            if (span > 0.0) s.fps = (float)((double)(n - 1) / span);
        }
    }

    // Mean frame time of the most recent frames (at least the last one).
    {
        const uint64_t since = newest > recentTicks ? newest - recentTicks : 0;
        size_t n = CountSince(times, since);
        if (n < 2) n = 2;
        const uint64_t first = times[times.size() - n];
        s.frameTimeMs = (float)((double)(newest - first) * msPerTick / (double)(n - 1));
    }

    // Lows from every frame time in the history.
    std::vector<float> ft;
    ft.reserve(times.size() - 1);
    for (size_t i = 1; i < times.size(); i++) ft.push_back((float)((double)(times[i] - times[i - 1]) * msPerTick));
    s.samples = (int)ft.size();
    const float p99 = FrameTimePercentile(ft, 99.0);
    const float p999 = FrameTimePercentile(ft, 99.9);
    s.low1Fps = p99 > 0.0f ? 1000.0f / p99 : 0.0f;
    s.low01Fps = p999 > 0.0f ? 1000.0f / p999 : 0.0f;
    return s;
}

void RecentFrameTimesMs(const std::deque<uint64_t>& times, size_t maxCount, double ticksPerSecond,
                        std::vector<float>& out)
{
    out.clear();
    if (times.size() < 2 || maxCount == 0 || ticksPerSecond <= 0.0) return;
    const size_t n = std::min(maxCount, times.size() - 1);
    const double msPerTick = 1000.0 / ticksPerSecond;
    for (size_t i = times.size() - n; i < times.size(); i++)
        out.push_back((float)((double)(times[i] - times[i - 1]) * msPerTick));
}

} // namespace fps
