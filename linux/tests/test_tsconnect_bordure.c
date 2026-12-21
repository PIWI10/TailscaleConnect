/* TailscaleConnect — conversion de la bordure Hyprland vers la table Lua de hl.config. */
#include "tsconnect_garde.h"

#include <stdio.h>
#include <string.h>

static int echecs = 0;

static void attendu(const char *entree, const char *sortie_attendue) {
    char out[256];
    bool ok = tsconnect_bordure_vers_lua(entree, out, sizeof(out));
    if (sortie_attendue == NULL) {
        if (ok) {
            fprintf(stderr, "ÉCHEC : « %s » aurait dû être refusé, obtenu %s\n", entree, out);
            echecs++;
        }
        return;
    }
    if (!ok || strcmp(out, sortie_attendue) != 0) {
        fprintf(stderr, "ÉCHEC : « %s »\n  attendu %s\n  obtenu  %s\n", entree, sortie_attendue, ok ? out : "(refus)");
        echecs++;
    }
}

int main(void) {
    /* Valeur réelle relevée sur le thème Solitude Glass (bordure remise à l'identique à la main). */
    attendu("66cacccc 33798186 45deg",
            "{ colors = { \"rgba(cacccc66)\", \"rgba(79818633)\" }, angle = 45 }");
    attendu("ff33ccff", "\"rgba(33ccffff)\"");
    attendu("0xee33ccff 0xee00ff99 90deg",
            "{ colors = { \"rgba(33ccffee)\", \"rgba(00ff99ee)\" }, angle = 90 }");
    attendu("ff33ccff 0deg", "{ colors = { \"rgba(33ccffff)\" }, angle = 0 }");
    /* Rien d'autre que de l'hexadécimal ne doit passer dans l'expression Lua. */
    attendu("ff33ccff\") os.execute(\"x", NULL);
    attendu("zz33ccff", NULL);
    attendu("", NULL);
    attendu("45deg", NULL);
    if (echecs) return 1;
    puts("test_tsconnect_bordure : ok");
    return 0;
}
