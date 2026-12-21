/*
 * TailscaleConnect — conversion de la bordure Hyprland, sans dépendance (testée seule).
 * `hyprctl getoption general:col.active_border -j` donne « AARRGGBB AARRGGBB 45deg » ;
 * `hl.config` attend des couleurs rgba(RRGGBBAA) dans une table Lua.
 */
#include "tsconnect_garde.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool tsconnect_bordure_vers_lua(const char *gradient, char *out, size_t cap) {
    if (!gradient || !out || cap < 16) return false;
    char couleurs[8][24];
    int n = 0;
    int angle = -1;
    char copie[192];
    snprintf(copie, sizeof(copie), "%s", gradient);
    char *etat = NULL;
    for (char *tok = strtok_r(copie, " ", &etat); tok; tok = strtok_r(NULL, " ", &etat)) {
        size_t l = strlen(tok);
        if (l > 3 && strcmp(tok + l - 3, "deg") == 0) {
            angle = atoi(tok);
            continue;
        }
        if (strncmp(tok, "0x", 2) == 0) { tok += 2; l -= 2; }
        if (l != 8 || n >= 8) return false;
        for (size_t i = 0; i < 8; ++i) {
            char c = tok[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
        }
        /* Hyprland affiche AARRGGBB ; rgba() attend RRGGBBAA. */
        snprintf(couleurs[n++], sizeof(couleurs[0]), "\"rgba(%.6s%.2s)\"", tok + 2, tok);
    }
    if (n == 0) return false;
    if (n == 1 && angle < 0) {
        snprintf(out, cap, "%s", couleurs[0]);
        return true;
    }
    size_t pos = (size_t)snprintf(out, cap, "{ colors = { ");
    for (int i = 0; i < n && pos < cap; ++i) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%s%s", i ? ", " : "", couleurs[i]);
    }
    if (pos < cap) pos += (size_t)snprintf(out + pos, cap - pos, " }, angle = %d }", angle < 0 ? 0 : angle);
    return pos < cap;
}
