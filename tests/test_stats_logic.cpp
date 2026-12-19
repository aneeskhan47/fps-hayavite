#include "test_framework.h"

#include "core/stats_logic.h"

TEST_CASE(EvaluateMetricState_NativeReadingWinsWhileLhwmLoads)
{
    CHECK_EQ(EvaluateMetricState(true, true, false, false, false), METRIC_OK);
    CHECK_EQ(EvaluateMetricState(true, false, false, false, false), METRIC_LOADING);
}

TEST_CASE(EvaluateMetricState_FallsBackToLhwmSensor)
{
    CHECK_EQ(EvaluateMetricState(true, false, true, true, true), METRIC_OK);
    CHECK_EQ(EvaluateMetricState(true, false, true, true, false), METRIC_UNAVAILABLE);   // no sensor
    CHECK_EQ(EvaluateMetricState(true, false, true, false, true), METRIC_UNAVAILABLE);   // LHWM failed
    CHECK_EQ(EvaluateMetricState(false, true, true, true, true), METRIC_UNAVAILABLE);    // no GPU at all
}

TEST_CASE(ResolveGpuIndex_PrefersSavedName)
{
    const std::vector<std::string> gpus = { "NVIDIA GeForce RTX 4060", "AMD Radeon RX 6600" };
    CHECK_EQ(ResolveGpuIndex(gpus, "AMD Radeon RX 6600", 0), 1);
    CHECK_EQ(ResolveGpuIndex(gpus, "NVIDIA GeForce RTX 4060", 1), 0);
    CHECK_EQ(ResolveGpuIndex(gpus, "Removed GPU", 1), 0);
}

TEST_CASE(ResolveGpuIndex_KeepsSavedIndexBetweenIdenticalGpus)
{
    const std::vector<std::string> gpus = { "NVIDIA GeForce RTX 3080", "NVIDIA GeForce RTX 3080" };
    CHECK_EQ(ResolveGpuIndex(gpus, "NVIDIA GeForce RTX 3080", 1), 1);
    CHECK_EQ(ResolveGpuIndex(gpus, "NVIDIA GeForce RTX 3080", 0), 0);
}

TEST_CASE(ResolveGpuIndex_MapsLegacyIndexThroughNameOrder)
{
    // v1.x saved an index into LHWM's name-sorted list: 0 = "AMD ...", 1 = "NVIDIA ...".
    const std::vector<std::string> gpus = { "NVIDIA GeForce RTX 4060", "AMD Radeon RX 6600" };
    CHECK_EQ(ResolveGpuIndex(gpus, "", 0), 1);
    CHECK_EQ(ResolveGpuIndex(gpus, "", 1), 0);
    CHECK_EQ(ResolveGpuIndex(gpus, nullptr, 5), 0);
    CHECK_EQ(ResolveGpuIndex({}, "anything", 0), 0);
}

static GpuAttachSlot Slot(const char* name, int nativeIndex, uint32_t vendor, bool claimed = false)
{
    GpuAttachSlot s;
    s.name = name;
    s.nativeIndex = nativeIndex;
    s.vendorId = vendor;
    s.claimed = claimed;
    return s;
}

TEST_CASE(MatchLhwmGpuNode_MatchesByNameThenUniqueVendor)
{
    const std::vector<GpuAttachSlot> slots = {
        Slot("NVIDIA GeForce RTX 4060", 0, 0x10DE),
        Slot("Intel(R) UHD Graphics 770", 1, 0x8086),
    };
    CHECK_EQ(MatchLhwmGpuNode(slots, "Intel(R) UHD Graphics 770", 0x8086), 1);
    CHECK_EQ(MatchLhwmGpuNode(slots, "NVIDIA GeForce RTX 4060 Laptop GPU", 0x10DE), 0);  // name differs
    CHECK_EQ(MatchLhwmGpuNode(slots, "AMD Radeon RX 6600", 0x1002), -1);
    CHECK_EQ(MatchLhwmGpuNode(slots, "Some GPU", 0), -1);   // unknown vendor: name only
}

TEST_CASE(MatchLhwmGpuNode_AmbiguousVendorIsNotGuessed)
{
    const std::vector<GpuAttachSlot> slots = {
        Slot("NVIDIA GeForce RTX 4090", 0, 0x10DE),
        Slot("NVIDIA GeForce RTX 3060", 1, 0x10DE),
    };
    CHECK_EQ(MatchLhwmGpuNode(slots, "NVIDIA GeForce RTX 4090 D", 0x10DE), -1);
    CHECK_EQ(MatchLhwmGpuNode(slots, "NVIDIA GeForce RTX 3060", 0x10DE), 1);
}

TEST_CASE(MatchLhwmGpuNode_SkipsClaimedAndLhwmOnlyEntries)
{
    const std::vector<GpuAttachSlot> slots = {
        Slot("NVIDIA GeForce RTX 4060", 0, 0x10DE, true),   // already has its LHWM node
        Slot("AMD Radeon RX 6600", -1, 0),                  // LHWM-only entry
    };
    CHECK_EQ(MatchLhwmGpuNode(slots, "NVIDIA GeForce RTX 4060", 0x10DE), -1);
    CHECK_EQ(MatchLhwmGpuNode(slots, "AMD Radeon RX 6600", 0x1002), -1);
}

TEST_CASE(IsNativeClockPath_RecognisesNativePrefix)
{
    CHECK(IsNativeClockPath("native:gpu-core"));
    CHECK(!IsNativeClockPath("/gpu-nvidia/0/clock/0"));
    CHECK(!IsNativeClockPath(""));
    CHECK(!IsNativeClockPath(nullptr));
}

TEST_CASE(FreqPathValid_OnlyAcceptsListedPaths)
{
    const std::vector<std::pair<std::string, std::string>> opts = {
        { "GPU Core", "/gpu-nvidia/0/clock/0" },
        { "GPU Core (native)", "native:gpu-core" },
    };
    CHECK(FreqPathValid("/gpu-nvidia/0/clock/0", opts));
    CHECK(FreqPathValid("native:gpu-core", opts));
    CHECK(!FreqPathValid("/gpu-nvidia/0/clock/1", opts));
    CHECK(!FreqPathValid("", opts));
    CHECK(!FreqPathValid(nullptr, opts));
}

TEST_CASE(SparkPush_KeepsNewestValuesWhenFull)
{
    float buf[3] = {};
    int n = 0;
    SparkPush(buf, n, 3, 1.f);
    SparkPush(buf, n, 3, 2.f);
    CHECK_EQ(n, 2);
    CHECK_NEAR(buf[1], 2.f, 0);
    SparkPush(buf, n, 3, 3.f);
    SparkPush(buf, n, 3, 4.f);
    CHECK_EQ(n, 3);
    CHECK_NEAR(buf[0], 2.f, 0);
    CHECK_NEAR(buf[1], 3.f, 0);
    CHECK_NEAR(buf[2], 4.f, 0);

    int zero = 0;
    SparkPush(buf, zero, 0, 9.f);
    CHECK_EQ(zero, 0);
}

TEST_CASE(ParsePowerStatus_DesktopHasNoBattery)
{
    CHECK(!ParsePowerStatus(1, 128, 255).present);   // "no system battery"
    CHECK(!ParsePowerStatus(255, 255, 255).present); // unknown status
}

TEST_CASE(ParsePowerStatus_LaptopStates)
{
    const BatteryReading onBattery = ParsePowerStatus(0, 1, 87);
    CHECK(onBattery.present);
    CHECK_EQ(onBattery.percent, 87);
    CHECK(!onBattery.pluggedIn);
    CHECK(!onBattery.charging);

    const BatteryReading charging = ParsePowerStatus(1, 1 | 8, 42);
    CHECK(charging.pluggedIn);
    CHECK(charging.charging);
    CHECK_EQ(charging.percent, 42);

    const BatteryReading full = ParsePowerStatus(1, 1, 100);   // plugged in, not charging
    CHECK(full.pluggedIn);
    CHECK(!full.charging);

    CHECK_EQ(ParsePowerStatus(0, 2, 255).percent, -1);         // percentage unknown
}

TEST_CASE(NameList_AddRemoveContains)
{
    char list[64] = "";
    CHECK(!NameListContains(list, "RTX 4060"));
    CHECK(NameListSet(list, sizeof(list), "RTX 4060", true));
    CHECK(NameListSet(list, sizeof(list), "Intel UHD 770", true));
    CHECK_STR(list, "RTX 4060|Intel UHD 770");
    CHECK(NameListContains(list, "RTX 4060"));
    CHECK(NameListContains(list, "Intel UHD 770"));
    CHECK(!NameListContains(list, "RTX 406"));        // whole names only
    CHECK(NameListSet(list, sizeof(list), "RTX 4060", true));   // no duplicates
    CHECK_STR(list, "Intel UHD 770|RTX 4060");
    CHECK(NameListSet(list, sizeof(list), "RTX 4060", false));
    CHECK_STR(list, "Intel UHD 770");
    CHECK(NameListSet(list, sizeof(list), "Intel UHD 770", false));
    CHECK_STR(list, "");
}

TEST_CASE(NameList_RejectsBadInput)
{
    char list[16] = "A|B";
    CHECK(!NameListSet(list, sizeof(list), "x|y", true));         // separator in a name
    CHECK(!NameListSet(list, sizeof(list), "", true));
    CHECK(!NameListSet(list, sizeof(list), "a very long gpu name", true));  // does not fit
    CHECK_STR(list, "A|B");                                        // unchanged
    CHECK(!NameListContains(list, ""));
    CHECK(!NameListContains(nullptr, "A"));
}
