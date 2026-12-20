# AMD ADLX headers

Headers from the AMD Device Library eXtra SDK, used by `src/gpu/gpu_adlx.cpp` to read AMD GPU
telemetry (usage, temperature, power, fan, clock, VRAM) from `amdadlx64.dll`, which ships with
the AMD Adrenalin driver. Nothing from AMD is bundled in the release: the DLL is loaded at
runtime from System32, and the app falls back to other sources when it is missing.

- Source: https://github.com/GPUOpen-LibrariesAndSDKs/ADLX (`SDK/Include`)
- Version: ADLX SDK 2.0 (build 125), commit 58f816d5e2d362cdd8ab6962bda0d16d0705d79f
- License: MIT, see `LICENSE`
