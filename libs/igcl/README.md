# Intel Graphics Control Library (IGCL)

The IGCL header and loader from Intel, used by `src/gpu/gpu_igcl.cpp` to read Intel Arc and
recent integrated GPU telemetry (usage, temperature, power, fan, clock, VRAM) from
`ControlLib.dll`, which ships with the Intel graphics driver. The DLL is loaded at runtime from
System32; nothing from Intel's driver is bundled in the release.

- Source: https://github.com/intel/drivers.gpu.control-library (`include/igcl_api.h`, `Source/cApiWrapper.cpp`)
- Commit: 1db55c364b15649427a71a05d950ab9c1eaf9a07
- License: Intel Software License Agreement, see `License.txt` (use and redistribution for
  Intel platforms, with the notice kept). Only used for Intel adapters.
- Built with `CTL_APIEXPORT` defined empty, so the wrapper's functions are not exported from the exe.
