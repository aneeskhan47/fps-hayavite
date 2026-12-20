#include "core/stats_logic.h"

#include <algorithm>
#include <cstring>

MetricState EvaluateMetricState(bool haveGpu, bool nativeHas, bool lhwmFinished, bool lhwmAvailable,
                                bool lhwmHas)
{
    if (haveGpu && nativeHas) return METRIC_OK;
    if (!lhwmFinished) return METRIC_LOADING;
    return (lhwmAvailable && haveGpu && lhwmHas) ? METRIC_OK : METRIC_UNAVAILABLE;
}

int ResolveGpuIndex(const std::vector<std::string>& names, const char* savedName, int savedIndex)
{
    const int count = (int)names.size();
    if (count <= 0) return 0;
    if (savedName && savedName[0]) {
        if (savedIndex >= 0 && savedIndex < count && names[savedIndex] == savedName)
            return savedIndex;  // keeps the right one of two identical GPUs
        for (int i = 0; i < count; i++)
            if (names[i] == savedName) return i;
        return 0;
    }
    std::vector<int> byName(count);
    for (int i = 0; i < count; i++) byName[i] = i;
    std::stable_sort(byName.begin(), byName.end(),
                     [&](int a, int b) { return strcmp(names[a].c_str(), names[b].c_str()) < 0; });
    return (savedIndex >= 0 && savedIndex < count) ? byName[savedIndex] : 0;
}

int MatchLhwmGpuNode(const std::vector<GpuAttachSlot>& slots, const char* nodeName, uint32_t nodeVendor)
{
    for (size_t i = 0; i < slots.size(); i++)
        if (!slots[i].claimed && slots[i].nativeIndex >= 0 && slots[i].name == nodeName)
            return (int)i;
    if (nodeVendor) {
        int candidate = -1, matches = 0;
        for (size_t i = 0; i < slots.size(); i++) {
            if (!slots[i].claimed && slots[i].nativeIndex >= 0 && slots[i].vendorId == nodeVendor) {
                candidate = (int)i;
                matches++;
            }
        }
        if (matches == 1) return candidate;
    }
    return -1;
}

bool IsNativeClockPath(const char* p) { return p && strncmp(p, "native:", 7) == 0; }

bool FreqPathValid(const char* p, const std::vector<std::pair<std::string, std::string>>& opts)
{
    if (!p || !p[0]) return false;
    for (const auto& e : opts)
        if (e.second == p) return true;
    return false;
}

void SparkPush(float* buf, int& n, int cap, float v)
{
    if (cap <= 0) return;
    if (n < cap)
        buf[n++] = v;
    else {
        memmove(buf, buf + 1, (size_t)(cap - 1) * sizeof(float));
        buf[cap - 1] = v;
    }
}

BatteryReading ParsePowerStatus(unsigned char acLineStatus, unsigned char batteryFlag,
                                unsigned char lifePercent)
{
    // BatteryFlag: 1 high, 2 low, 4 critical, 8 charging, 128 no system battery, 255 unknown.
    BatteryReading r;
    if (batteryFlag == 255 || (batteryFlag & 128)) return r;
    r.present = true;
    r.percent = lifePercent <= 100 ? (int)lifePercent : -1;
    r.pluggedIn = acLineStatus == 1;
    r.charging = (batteryFlag & 8) != 0;
    return r;
}

static bool NameListNext(const char*& s, std::string& out)
{
    if (!s || !*s) return false;
    const char* bar = strchr(s, '|');
    out.assign(s, bar ? (size_t)(bar - s) : strlen(s));
    s = bar ? bar + 1 : s + out.size();
    return true;
}

bool NameListContains(const char* list, const char* name)
{
    if (!name || !*name) return false;
    std::string item;
    for (const char* s = list; NameListNext(s, item);)
        if (item == name) return true;
    return false;
}

bool NameListSet(char* list, size_t cap, const char* name, bool present)
{
    if (!list || cap == 0 || !name || !*name || strchr(name, '|')) return false;
    std::string out;
    std::string item;
    for (const char* s = list; NameListNext(s, item);) {
        if (item.empty() || item == name) continue;
        if (!out.empty()) out += '|';
        out += item;
    }
    if (present) {
        if (!out.empty()) out += '|';
        out += name;
    }
    if (out.size() + 1 > cap) return false;
    memcpy(list, out.c_str(), out.size() + 1);
    return true;
}
