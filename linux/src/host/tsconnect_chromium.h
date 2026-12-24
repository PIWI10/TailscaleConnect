/* TailscaleConnect : la fenêtre active est-elle de la famille Chromium (navigateurs, applis Electron) sous Wayland ?
 * Chromium garde 16 bits par touche : « 👍 » (U+1F44D) y devient U+F44D. Sa propre saisie Unicode, elle, est juste. */
#pragma once

#include <stdbool.h>
#include <sys/types.h>

bool tsconnect_fenetre_chromium(void);      /* Hyprland ; faux ailleurs ou dans le doute */
bool tsconnect_programme_chromium(pid_t pid);
