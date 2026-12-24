#include "tsconnect_chromium.h"

#include "tr_json.h"
#include "util/tr_hypr.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Reconnu à ses fichiers, pas à son nom : les applis Electron s'appellent comme elles veulent. */
bool tsconnect_programme_chromium(pid_t pid) {
    char lien[64], exe[PATH_MAX];
    if (pid <= 1) return false;
    snprintf(lien, sizeof(lien), "/proc/%ld/exe", (long)pid);
    ssize_t n = readlink(lien, exe, sizeof(exe) - 1);
    if (n <= 0) return false;
    exe[n] = '\0';
    char *barre = strrchr(exe, '/');
    if (!barre) return false;
    *barre = '\0';
    static const char *const FICHIERS[] = { "chrome_100_percent.pak", "v8_context_snapshot.bin", "chrome_crashpad_handler" };
    for (size_t i = 0; i < sizeof(FICHIERS) / sizeof(FICHIERS[0]); ++i) {
        char f[PATH_MAX + 96];
        snprintf(f, sizeof(f), "/proc/%ld/root%s/%s", (long)pid, exe, FICHIERS[i]);      /* « root » : dans un Flatpak, son propre disque */
        if (access(f, F_OK) == 0) return true;
        snprintf(f, sizeof(f), "%s/%s", exe, FICHIERS[i]);
        if (access(f, F_OK) == 0) return true;
    }
    return false;
}

bool tsconnect_fenetre_chromium(void) {
#ifdef TSCONNECT_BANC_ESSAI
    if (getenv("TSCONNECT_BANC_CHROMIUM")) return true;
#endif
    if (!getenv("HYPRLAND_INSTANCE_SIGNATURE")) return false;
    tr_jv_t *f = tr_hypr_ctl_json("activewindow", 500, 65536);
    bool oui = tr_jv_is_obj(f) && !tr_jv_bool(tr_jv_get(f, "xwayland"), true) &&
               tsconnect_programme_chromium((pid_t)tr_jv_i64(tr_jv_get(f, "pid"), 0));
    tr_json_free(f);
    return oui;
}
