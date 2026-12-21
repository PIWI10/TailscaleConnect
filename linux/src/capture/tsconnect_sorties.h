#pragma once
/* TailscaleConnect — liste des écrans par wl_output, quand `hyprctl` n'est pas disponible (sway, river…). */
#include "tr_capture.h"

/* Remplit `out` (au plus max_out écrans). Renvoie le nombre d'écrans, ou -1 si Wayland est injoignable. */
int tsconnect_lister_sorties_wayland(tr_display_t *out, int max_out);
