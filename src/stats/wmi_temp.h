// CPU temperature via WMI (OpenHardwareMonitor namespace or ACPI thermal zone) — fallback
// for when LibreHardwareMonitor has no CPU temperature sensor.
#pragma once

bool  InitWMI();
void  ShutdownWMI();
float QueryCpuTemperature();  // °C, 0 if unavailable
