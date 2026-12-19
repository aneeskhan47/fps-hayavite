#include "test_framework.h"

#include "fps/frame_window.h"

using namespace fps;

// Presents every `step` ticks from `start` (inclusive) to `end` (inclusive).
static std::deque<uint64_t> Presents(uint64_t start, uint64_t end, uint64_t step)
{
    std::deque<uint64_t> d;
    for (uint64_t t = start; t <= end; t += step) d.push_back(t);
    return d;
}

// Timestamps (ms ticks, 1000 ticks/s) from a list of frame times.
static std::deque<uint64_t> FromFrameTimes(const std::vector<uint64_t>& frameTimesMs)
{
    std::deque<uint64_t> d = { 0 };
    for (uint64_t ft : frameTimesMs) d.push_back(d.back() + ft);
    return d;
}

TEST_CASE(FrameStats_SteadyRate)
{
    const auto t = Presents(0, 1000, 10);   // 101 presents over 1 s at 1000 ticks/s
    const FrameStats s = ComputeFrameStats(t, 1000, 250, 1000.0);
    CHECK_NEAR(s.fps, 100.0, 1e-3);
    CHECK_NEAR(s.frameTimeMs, 10.0, 1e-3);
    CHECK_NEAR(s.low1Fps, 100.0, 1e-3);
    CHECK_NEAR(s.low01Fps, 100.0, 1e-3);
    CHECK_EQ(s.samples, 100);
}

TEST_CASE(FrameStats_SlowGameStillReportsRate)
{
    // 15 fps: frame gaps of 66 ms must not read as "no frames".
    const uint64_t qpc = 10000000;   // 10 MHz, typical QPC
    const auto t = Presents(0, qpc, qpc / 15);
    const FrameStats s = ComputeFrameStats(t, qpc, qpc / 4, (double)qpc);
    CHECK_NEAR(s.fps, 15.0, 0.01);
    CHECK_NEAR(s.frameTimeMs, 1000.0 / 15.0, 0.01);
}

TEST_CASE(FrameStats_FpsUsesOnlyTheLastSecond)
{
    // 10 s of history: 9 s at 50 fps, then 1 s at 100 fps.
    std::vector<uint64_t> ft(450, 20);
    ft.insert(ft.end(), 100, 10);
    const FrameStats s = ComputeFrameStats(FromFrameTimes(ft), 1000, 250, 1000.0);
    CHECK_NEAR(s.fps, 100.0, 1e-3);
    CHECK_NEAR(s.frameTimeMs, 10.0, 1e-3);
    CHECK_NEAR(s.low1Fps, 50.0, 1e-3);   // the lows see the whole history
}

TEST_CASE(FrameStats_LowsCatchStutter)
{
    // 1000 frames: 980 at 10 ms, 15 at 25 ms, 5 at 100 ms.
    std::vector<uint64_t> ft(980, 10);
    ft.insert(ft.end(), 15, 25);
    ft.insert(ft.end(), 5, 100);
    const FrameStats s = ComputeFrameStats(FromFrameTimes(ft), 1000000, 250, 1000.0);
    CHECK_EQ(s.samples, 1000);
    CHECK_NEAR(s.low1Fps, 40.0, 1e-3);    // 99th percentile frame time = 25 ms
    CHECK_NEAR(s.low01Fps, 10.0, 1e-3);   // 99.9th percentile frame time = 100 ms
}

TEST_CASE(FrameStats_RareSpikeOnlyMovesPointOneLow)
{
    // A single 100 ms hitch in 1000 frames is below 1% but above 0.1%.
    std::vector<uint64_t> ft(999, 10);
    ft.push_back(100);
    const FrameStats s = ComputeFrameStats(FromFrameTimes(ft), 1000000, 250, 1000.0);
    CHECK_NEAR(s.low1Fps, 100.0, 1e-3);
    CHECK_NEAR(s.low01Fps, 10.0, 1e-3);
}

TEST_CASE(FrameStats_NotEnoughPresentsIsZero)
{
    CHECK_NEAR(ComputeFrameStats({}, 1000, 250, 1000.0).fps, 0.0, 0);
    CHECK_NEAR(ComputeFrameStats({ 500 }, 1000, 250, 1000.0).low1Fps, 0.0, 0);
    const FrameStats same = ComputeFrameStats({ 500, 500 }, 1000, 250, 1000.0);
    CHECK_NEAR(same.fps, 0.0, 0);
    CHECK_NEAR(same.low1Fps, 0.0, 0);
    CHECK_NEAR(ComputeFrameStats({ 0, 10 }, 1000, 250, 0.0).fps, 0.0, 0);
}

TEST_CASE(FrameTimePercentile_NearestRank)
{
    std::vector<float> v = { 5, 1, 4, 2, 3 };
    CHECK_NEAR(FrameTimePercentile(v, 50.0), 3.0, 0);
    CHECK_NEAR(FrameTimePercentile(v, 100.0), 5.0, 0);
    CHECK_NEAR(FrameTimePercentile(v, 0.0), 1.0, 0);
    CHECK_NEAR(FrameTimePercentile(v, 80.0), 4.0, 0);
    std::vector<float> empty;
    CHECK_NEAR(FrameTimePercentile(empty, 99.0), 0.0, 0);
}

TEST_CASE(TrimChains_KeepsWindowAndDropsSilentChains)
{
    ChainHistory chains;
    chains[1] = Presents(0, 5000, 10);
    chains[2] = Presents(0, 500, 10);   // stopped presenting 4.5 s ago
    chains[3] = {};
    TrimChains(chains, 1000);
    CHECK_EQ(chains.size(), (size_t)1);
    CHECK(chains.count(1) == 1);
    CHECK_EQ(chains[1].front(), (uint64_t)4000);
    CHECK_EQ(chains[1].back(), (uint64_t)5000);
}

TEST_CASE(BusiestChain_PicksGameViewOverLauncher)
{
    const uint64_t qpc = 1000000;   // 1 MHz
    ChainHistory chains;
    chains[0xA] = Presents(0, qpc, 16667);   // ~60 fps launcher window
    chains[0xB] = Presents(0, qpc, 6944);    // ~144 fps game view
    const auto* busiest = BusiestChain(chains, qpc);
    CHECK(busiest == &chains[0xB]);
    CHECK_NEAR(ComputeFrameStats(*busiest, qpc, qpc / 4, (double)qpc).fps, 144.0, 0.5);

    ChainHistory none;
    CHECK(BusiestChain(none, qpc) == nullptr);
}

TEST_CASE(BusiestChain_CountsOnlyRecentPresents)
{
    ChainHistory chains;
    chains[1] = Presents(0, 10000, 5);       // fast, but its history is old...
    chains[2] = Presents(9000, 12000, 10);   // ...this one is the one presenting now
    CHECK(BusiestChain(chains, 1000) == &chains[2]);
}

TEST_CASE(RecentFrameTimesMs_ReturnsNewestOldestFirst)
{
    const std::deque<uint64_t> t = FromFrameTimes({ 10, 20, 30, 40 });
    std::vector<float> out;
    RecentFrameTimesMs(t, 2, 1000.0, out);
    CHECK_EQ(out.size(), (size_t)2);
    CHECK_NEAR(out[0], 30.0, 1e-4);
    CHECK_NEAR(out[1], 40.0, 1e-4);
    RecentFrameTimesMs(t, 100, 1000.0, out);
    CHECK_EQ(out.size(), (size_t)4);
    CHECK_NEAR(out[0], 10.0, 1e-4);
    RecentFrameTimesMs({ 5 }, 10, 1000.0, out);
    CHECK(out.empty());
}
