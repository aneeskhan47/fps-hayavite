# PresentMon PresentData (vendored)

Source: https://github.com/GameTechDev/PresentMon
Version: v2.3.1 (commit 717c5bf14e80a4a06b70cd16415ae8d40a7ce201)
License: MIT (see LICENSE.txt)

Only the ETW capture/analysis library (`PresentData/`) and the three small
`IntelPresentMon/CommonUtilities` files it depends on (`Hash.h`, `Hash.cpp`,
`Meta.h`, `win/WinAPI.h`) are included. Files are unmodified.

v2.3.1 is the newest release whose PresentData does not depend on PresentMon's
logging framework and the cereal library.
