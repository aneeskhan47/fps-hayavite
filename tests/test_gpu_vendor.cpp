#include "test_framework.h"

#include "gpu/gpu_vendor.h"

TEST_CASE(CounterRate_WattsFromEnergy)
{
    // 1500 J -> 1650 J over 2 s = 75 W
    CHECK(gpu::CounterRate(1500.0, 10.0, 1650.0, 12.0) == 75.0);
    // busy seconds over elapsed seconds = load fraction
    CHECK(gpu::CounterRate(4.0, 100.0, 4.5, 101.0) == 0.5);
}

TEST_CASE(CounterRate_RejectsBadSnapshots)
{
    CHECK(gpu::CounterRate(10.0, 5.0, 20.0, 5.0) < 0.0);   // no time passed
    CHECK(gpu::CounterRate(10.0, 6.0, 20.0, 5.0) < 0.0);   // clock went backwards
    CHECK(gpu::CounterRate(50.0, 5.0, 20.0, 6.0) < 0.0);   // counter reset
}
