// Live stat tray icons (Tray Icons page): the value drawn as a number in the notification area,
// either on the app's own icon (one stat, all selected stats in its tooltip) or one icon per stat.
// Only while the overlay runs, like the app's tray icon.
#pragma once

// Refreshes the icons once a second (cheap to call every frame). Adds, updates or removes icons
// to match g_Config, so settings changes apply on the next refresh.
void UpdateTrayStats();
// Removes the per-stat icons and gives the app icon its logo back (call before the window goes).
void RemoveTrayStats();
// Redraw everything on the next UpdateTrayStats. reAdd = the icons are gone and must be added
// again (Explorer restarted); otherwise they are only redrawn (something reset the app icon).
void InvalidateTrayStats(bool reAdd);
// True while the combined icon replaces the app's logo (the app's tooltip code must not reset it).
bool TrayStatsOwnAppIcon();
