#include "test_framework.h"

#include "core/sensor_names.h"

TEST_CASE(IsLhwmGpuHardwareNode_AcceptsDiscreteGpus)
{
    CHECK(IsLhwmGpuHardwareNode("NVIDIA GeForce RTX 4060"));
    CHECK(IsLhwmGpuHardwareNode("NVIDIA GeForce GTX 1080 Ti"));
    CHECK(IsLhwmGpuHardwareNode("AMD Radeon RX 7900 XTX"));
    CHECK(IsLhwmGpuHardwareNode("AMD Radeon Pro W7900"));
    CHECK(IsLhwmGpuHardwareNode("Intel(R) Arc(TM) A770 Graphics"));
}

TEST_CASE(IsLhwmGpuHardwareNode_AcceptsIntegratedGpus)
{
    CHECK(IsLhwmGpuHardwareNode("AMD Radeon(TM) Graphics"));   // ROG Ally / APUs
    CHECK(IsLhwmGpuHardwareNode("AMD Radeon 780M"));
    CHECK(IsLhwmGpuHardwareNode("Intel(R) UHD Graphics 770"));
    CHECK(IsLhwmGpuHardwareNode("Intel(R) Iris(R) Xe Graphics"));
}

TEST_CASE(IsLhwmGpuHardwareNode_RejectsOtherHardware)
{
    CHECK(!IsLhwmGpuHardwareNode("AMD Ryzen 7 5800X"));
    CHECK(!IsLhwmGpuHardwareNode("Intel Core i9-13900K"));
    CHECK(!IsLhwmGpuHardwareNode("Generic Memory"));
    CHECK(!IsLhwmGpuHardwareNode("Samsung SSD 980 PRO 1TB"));
}

TEST_CASE(IsGpuMemoryClockSensor_DetectsMemoryClocks)
{
    CHECK(IsGpuMemoryClockSensor("GPU Memory Clock"));
    CHECK(IsGpuMemoryClockSensor("memory clock"));
    CHECK(IsGpuMemoryClockSensor("HBM"));
    CHECK(IsGpuMemoryClockSensor("VRAM Clock"));
    CHECK(!IsGpuMemoryClockSensor("GPU Core"));
    CHECK(!IsGpuMemoryClockSensor("GPU Shader"));
}

TEST_CASE(VramTotalSensorPriority_PrefersGpuMemoryTotalOverShared)
{
    CHECK_EQ(VramTotalSensorPriority("GPU Memory Total"), 100);
    CHECK_EQ(VramTotalSensorPriority("D3D Dedicated Memory Total"), 80);
    CHECK_EQ(VramTotalSensorPriority("Memory Total"), 50);
    CHECK_EQ(VramTotalSensorPriority("GPU Shared Memory Total"), -1);
    CHECK_EQ(VramTotalSensorPriority("GPU Memory Used"), -1);
    CHECK(VramTotalSensorPriority("GPU Memory Total") > VramTotalSensorPriority("D3D Dedicated Memory Total"));
}

TEST_CASE(IsAmdSocCpuTempSensorName_DoesNotMatchSocket)
{
    CHECK(IsAmdSocCpuTempSensorName("SoC"));
    CHECK(IsAmdSocCpuTempSensorName("Tdie SOC"));
    CHECK(!IsAmdSocCpuTempSensorName("CPU Socket"));
    CHECK(!IsAmdSocCpuTempSensorName("Core (Tctl/Tdie)"));
}

TEST_CASE(CpuTempFallbackPriority_PrefersCoreTctlTdie)
{
    CHECK_EQ(CpuTempFallbackPriority("Core (Tctl/Tdie)"), 100);
    CHECK_EQ(CpuTempFallbackPriority("Tctl"), 80);
    CHECK_EQ(CpuTempFallbackPriority("CCD1 (Tdie)"), 60);
    CHECK_EQ(CpuTempFallbackPriority("CPU Package"), 10);
}
