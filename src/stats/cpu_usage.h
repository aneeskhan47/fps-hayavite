// CPU usage in percent (PDH "% Processor Utility", GetSystemTimes fallback).
#pragma once

float GetCpuUsage();       // call about once per second; the first call seeds the counters
void  ShutdownCpuUsage();
