#include "fps/frame_window.h"

namespace fps {

float TrimAndComputeFps(ChainHistory& chains, uint64_t windowTicks, double ticksPerSecond)
{
    const std::deque<uint64_t>* best = nullptr;
    for (auto it = chains.begin(); it != chains.end();) {
        auto& times = it->second;
        if (times.empty()) { it = chains.erase(it); continue; }
        const uint64_t newest = times.back();
        while (!times.empty() && newest - times.front() > windowTicks) times.pop_front();
        if (times.empty()) { it = chains.erase(it); continue; }
        if (!best || times.size() > best->size()) best = &times;
        ++it;
    }

    if (!best || best->size() < 2 || ticksPerSecond <= 0.0) return 0.0f;
    const double span = (double)(best->back() - best->front()) / ticksPerSecond;
    return span > 0.0 ? (float)((double)(best->size() - 1) / span) : 0.0f;
}

} // namespace fps
