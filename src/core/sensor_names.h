// Classification of LibreHardwareMonitor hardware / sensor names.
#pragma once

#include <string>

// True for LHWM "GPU" hardware nodes we should bind sensors to (discrete + integrated).
bool IsLhwmGpuHardwareNode(const std::string& name);

// Memory / HBM / VRAM clocks — excluded from the GPU core clock list.
bool IsGpuMemoryClockSensor(const std::string& name);

// Which "*Memory Total*" sensor is the GPU's VRAM size: higher wins, -1 = not VRAM total.
int VramTotalSensorPriority(const std::string& sensorName);

// AMD "SoC" CPU temperature (not "Socket").
bool IsAmdSocCpuTempSensorName(const std::string& sensorName);

// Fallback CPU temperature choice when neither SoC nor Package exists: higher wins.
int CpuTempFallbackPriority(const std::string& sensorName);
