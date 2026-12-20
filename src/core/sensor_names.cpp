#include "core/sensor_names.h"

#include <cctype>

// True for LHWM "GPU" hardware nodes we should bind sensors to (discrete + integrated).
// Names like "AMD Radeon(TM) Graphics" (ROG Ally / APUs) never matched only "Radeon RX" / GeForce,
// so g_gpuCount stayed 0 and GPU stats were N/A.
bool IsLhwmGpuHardwareNode(const std::string& name)
{
    if (name.find("GeForce") != std::string::npos) return true;
    if (name.find("RTX") != std::string::npos) return true;
    if (name.find("GTX") != std::string::npos) return true;
    if (name.find("Radeon RX") != std::string::npos) return true;
    if (name.find("Radeon Pro") != std::string::npos) return true;
    if (name.find("NVIDIA") != std::string::npos) return true;
    if (name.find("Intel") != std::string::npos && name.find("Arc") != std::string::npos) return true;

    // AMD integrated: "Radeon" present but not discrete RX / Pro product lines
    if (name.find("Radeon") != std::string::npos &&
        name.find("Radeon RX") == std::string::npos && name.find("Radeon Pro") == std::string::npos) {
        if (name.find("Graphics") != std::string::npos) return true;
        if (name.find("780M") != std::string::npos || name.find("760M") != std::string::npos ||
            name.find("740M") != std::string::npos ||
            name.find("680M") != std::string::npos || name.find("660M") != std::string::npos)
            return true;
    }

    if (name.find("Intel") != std::string::npos && name.find("Graphics") != std::string::npos) {
        if (name.find("UHD") != std::string::npos || name.find("HD Graphics") != std::string::npos ||
            name.find("Iris") != std::string::npos)
            return true;
    }

    return false;
}

bool IsGpuMemoryClockSensor(const std::string& name)
{
    std::string n;
    n.reserve(name.size());
    for (char c : name)
        n += (char)tolower((unsigned char)c);
    if (n.find("memory") != std::string::npos && n.find("clock") != std::string::npos)
        return true;
    if (n.find("hbm") != std::string::npos)
        return true;
    if (n.find("vram") != std::string::npos && n.find("clock") != std::string::npos)
        return true;
    return false;
}

// LHWM exposes several "*Memory Total*" sensors on APUs (e.g. ROG Ally). "Shared Memory Total"
// contains the substring "Memory Total" and can overwrite "GPU Memory Total" (last match wins).
// Prefer the same row users see in LHM: GPU Memory Total, then dedicated/D3D, not shared pool.
int VramTotalSensorPriority(const std::string& sensorName)
{
    std::string n;
    n.reserve(sensorName.size());
    for (char c : sensorName)
        n += (char)tolower((unsigned char)c);
    if (n.find("shared") != std::string::npos)
        return -1;
    if (n.find("gpu memory total") != std::string::npos)
        return 100;
    if (n.find("dedicated memory total") != std::string::npos || n.find("d3d dedicated") != std::string::npos)
        return 80;
    if (n.find("memory total") != std::string::npos)
        return 50;
    return -1;
}

// LHM AMD "Soc" (SoC) — must not match "Socket" (substring "Soc" inside "Socket").
bool IsAmdSocCpuTempSensorName(const std::string& sensorName)
{
    std::string n;
    n.reserve(sensorName.size());
    for (char c : sensorName)
        n += (char)tolower((unsigned char)c);
    if (n.find("socket") != std::string::npos)
        return false;
    if (n == "soc")
        return true;
    if (n.find("soc") != std::string::npos)
        return true;
    return false;
}

// When SoC / Package is absent, prefer the same die reading users watch in LHM (Core Tctl/Tdie).
int CpuTempFallbackPriority(const std::string& sensorName)
{
    std::string n;
    n.reserve(sensorName.size());
    for (char c : sensorName)
        n += (char)tolower((unsigned char)c);
    const bool hasCore = (n.find("core") != std::string::npos);
    const bool hasTctl = (n.find("tctl") != std::string::npos);
    const bool hasTdie = (n.find("tdie") != std::string::npos);
    const bool hasCcd  = (n.find("ccd") != std::string::npos);
    if (hasCore && (hasTctl || hasTdie))
        return 100;
    if (hasCcd)
        return 60;
    if (hasTctl || hasTdie)
        return 80;
    return 10;
}
