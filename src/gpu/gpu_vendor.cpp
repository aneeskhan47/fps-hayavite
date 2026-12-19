#include "gpu/gpu_vendor.h"

namespace gpu {

double CounterRate(double prevValue, double prevTime, double value, double time)
{
    const double dt = time - prevTime;
    const double dv = value - prevValue;
    if (!(dt > 0.0) || dv < 0.0) return -1.0;
    return dv / dt;
}

} // namespace gpu
