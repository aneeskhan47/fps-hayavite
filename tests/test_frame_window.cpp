#include "test_framework.h"

#include "fps/frame_window.h"

using fps::ChainHistory;
using fps::TrimAndComputeFps;

// Presents every `step` ticks from `start` (inclusive) to `end` (inclusive).
static std::deque<uint64_t> Presents(uint64_t start, uint64_t end, uint64_t step)
{
    std::deque<uint64_t> d;
    for (uint64_t t = start; t <= end; t += step) d.push_back(t);
    return d;
}

TEST_CASE(FrameWindow_SteadyRate)
{
    ChainHistory chains;
    chains[1] = Presents(0, 1000, 10);   // 101 presents over 1 s at 1000 ticks/s
    CHECK_NEAR(TrimAndComputeFps(chains, 1000, 1000.0), 100.0, 1e-3);
}

TEST_CASE(FrameWindow_DropsPresentsOlderThanWindow)
{
    ChainHistory chains;
    chains[1] = Presents(0, 2000, 10);
    CHECK_NEAR(TrimAndComputeFps(chains, 1000, 1000.0), 100.0, 1e-3);
    CHECK_EQ(chains[1].size(), (size_t)101);
    CHECK_EQ(chains[1].front(), (uint64_t)1000);
}

TEST_CASE(FrameWindow_PicksBusiestSwapChain)
{
    const uint64_t qpc = 1000000;   // 1 MHz
    ChainHistory chains;
    chains[0xA] = Presents(0, qpc, 16667);   // ~60 fps launcher window
    chains[0xB] = Presents(0, qpc, 6944);    // ~144 fps game view
    CHECK_NEAR(TrimAndComputeFps(chains, qpc, (double)qpc), 144.0, 0.5);
}

TEST_CASE(FrameWindow_SlowGameStillReportsRate)
{
    // 15 fps: frame gaps of 66 ms must not read as "no frames".
    const uint64_t qpc = 10000000;   // 10 MHz, typical QPC
    ChainHistory chains;
    chains[1] = Presents(0, qpc, qpc / 15);
    CHECK_NEAR(TrimAndComputeFps(chains, qpc, (double)qpc), 15.0, 0.01);
}

TEST_CASE(FrameWindow_NotEnoughPresentsIsZero)
{
    ChainHistory empty;
    CHECK_NEAR(TrimAndComputeFps(empty, 1000, 1000.0), 0.0, 0);

    ChainHistory single;
    single[1] = { 500 };
    CHECK_NEAR(TrimAndComputeFps(single, 1000, 1000.0), 0.0, 0);

    ChainHistory sameTime;
    sameTime[1] = { 500, 500 };
    CHECK_NEAR(TrimAndComputeFps(sameTime, 1000, 1000.0), 0.0, 0);
}

TEST_CASE(FrameWindow_EmptyChainsAreRemoved)
{
    ChainHistory chains;
    chains[1] = {};
    chains[2] = Presents(0, 1000, 100);
    CHECK_NEAR(TrimAndComputeFps(chains, 1000, 1000.0), 10.0, 1e-3);
    CHECK_EQ(chains.size(), (size_t)1);
    CHECK(chains.count(2) == 1);
}
