// Frame-rate math over present timestamps, kept separate from the ETW plumbing so it can be
// unit tested.
#pragma once

#include <cstdint>
#include <deque>
#include <unordered_map>

namespace fps {

// Present timestamps (QPC ticks, oldest first) per swap chain of the tracked process.
using ChainHistory = std::unordered_map<uint64_t, std::deque<uint64_t>>;

// Trims every chain to the window of `windowTicks` ending at its newest present (dropping
// chains that become empty) and returns the frame rate of the busiest chain: presents per
// second between its first and last timestamp. Games may own several swap chains (launcher UI,
// tool windows); the busiest one is the game view. Returns 0 with fewer than two presents.
float TrimAndComputeFps(ChainHistory& chains, uint64_t windowTicks, double ticksPerSecond);

} // namespace fps
