#include "tsconnect_fichiers.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void tsconnect_dossier_xdg(const char *var, const char *defaut, const char *sous, char *out, size_t cap) {
    const char *xdg = getenv(var);
    if (xdg && xdg[0] == '/') {
        snprintf(out, cap, "%s/%s", xdg, sous);
    } else {
        const char *home = getenv("HOME");
        snprintf(out, cap, "%s/%s/%s", home ? home : "/tmp", defaut, sous);
    }
}

void tsconnect_creer_parents(const char *chemin) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", chemin);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0700);
            *p = '/';
        }
    }
}

void tsconnect_maintenant_iso(char *out, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, cap, "%Y-%m-%dT%H:%M:%S%z", &tmv);
}

bool tsconnect_remplacer(const char *chemin, const char *texte) {
    char vrai[PATH_MAX], tmp[PATH_MAX + 16];
    if (!realpath(chemin, vrai)) snprintf(vrai, sizeof(vrai), "%s", chemin);
    struct stat st;
    mode_t droits = stat(vrai, &st) == 0 ? st.st_mode & 0777 : 0600;
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", vrai);
    int fd = mkstemp(tmp);
    if (fd < 0) return false;
    size_t reste = strlen(texte);
    bool ok = fchmod(fd, droits) == 0;
    while (ok && reste > 0) {
        ssize_t n = write(fd, texte, reste);
        ok = n > 0;
        if (ok) { texte += n; reste -= (size_t)n; }
    }
    ok = ok && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    ok = ok && rename(tmp, vrai) == 0;
    if (!ok) (void)unlink(tmp);
    return ok;
}

char *tsconnect_lire(const char *chemin, size_t max, bool fin, size_t *longueur) {
    FILE *f = fopen(chemin, "r");
    if (!f) return NULL;
    char *buf = malloc(max + 1);
    if (buf && fin && fseek(f, 0, SEEK_END) == 0) {
        long taille = ftell(f);
        (void)fseek(f, taille > (long)max ? taille - (long)max : 0, SEEK_SET);
    }
    size_t n = buf ? fread(buf, 1, max, f) : 0;
    fclose(f);
    if (!buf) return NULL;
    buf[n] = '\0';
    if (longueur) *longueur = n;
    return buf;
}
