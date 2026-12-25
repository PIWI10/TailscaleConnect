/* TailscaleConnect : écrire ses fichiers sans jamais en laisser la moitié. (La liste : shared/tsconnect/test_tsc_liste.c.) */
#include "tsconnect_fichiers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

static void fichiers(void) {
    char d[] = "/tmp/tsc-reglages-XXXXXX", vrai[64], lien[64];
    VERIF(mkdtemp(d) != NULL);
    snprintf(vrai, sizeof(vrai), "%s/vrai", d);
    snprintf(lien, sizeof(lien), "%s/lien", d);
    VERIF(tsconnect_remplacer(vrai, "un") && symlink(vrai, lien) == 0 && chmod(vrai, 0640) == 0 && tsconnect_remplacer(lien, "deux deux"));
    struct stat st;
    VERIF(lstat(lien, &st) == 0 && S_ISLNK(st.st_mode) && stat(vrai, &st) == 0 && (st.st_mode & 0777) == 0640);
    size_t n = 0;
    char *t = tsconnect_lire(vrai, 4, true, &n);
    VERIF(t && n == 4 && strcmp(t, "deux") == 0);
    free(t);
    VERIF(!tsconnect_lire("/nulle/part", 4, false, NULL) && !tsconnect_remplacer("/nulle/part/x", "x"));
    unlink(lien); unlink(vrai); rmdir(d);
}

int main(void) {
    fichiers();
    return nb_echecs != 0;
}
