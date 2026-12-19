// PawnIO kernel driver (needed by LibreHardwareMonitor): install / update from the embedded
// installer and enforce the reboot that a fresh install requires.
#pragma once

// Blocks until PawnIO is present and at least as new as the bundled installer, or exits the app.
void EnforcePawnIOOrExit();
