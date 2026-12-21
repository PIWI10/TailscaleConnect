/* TailscaleConnect : JSON du lien de connexion et matrice de son QR code. */
#include "tsconnect_lien.h"
#include "MiniQr.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

int main(void) {
    char out[8192];
    const char *url = "https://atelier.exemple.ts.net:7443";
    int n = tsconnect_lien_json(url, NULL, out, sizeof(out));
    VERIF(n > 0);
    VERIF(strncmp(out, "{\"pret\":true,\"url\":\"https://atelier.exemple.ts.net:7443\",\"taille\":", 66) == 0);

    /* La matrice publiée est exactement celle de MiniQr, ligne par ligne. */
    uint8_t qr[MINIQR_BUF_LEN];
    VERIF(miniqr_encode((const uint8_t *)url, strlen(url), qr));
    int t = miniqr_getSize(qr);
    char attendu[32];
    snprintf(attendu, sizeof(attendu), "\"taille\":%d,", t);
    VERIF(strstr(out, attendu) != NULL);
    const char *m = strstr(out, "\"modules\":\"");
    VERIF(m != NULL);
    if (m) {
        m += strlen("\"modules\":\"");
        VERIF(strlen(m) == (size_t)(t * t) + 2);   /* modules + "} */
        int ok = 1;
        for (int y = 0; y < t; ++y)
            for (int x = 0; x < t; ++x)
                if ((m[y * t + x] == '1') != miniqr_getModule(qr, x, y)) ok = 0;
        VERIF(ok);
        /* Motif de repérage en haut à gauche : ligne 0 = 7 modules sombres. */
        VERIF(strncmp(m, "1111111", 7) == 0);
    }

    /* Pas de lien : raison neutralisée (pas de guillemet ni d'antislash qui casserait le JSON). */
    n = tsconnect_lien_json("", "tailscale \"arrêté\"\\", out, sizeof(out));
    VERIF(n > 0);
    VERIF(strcmp(out, "{\"pret\":false,\"raison\":\"tailscale  arrêté  \"}") == 0);
    n = tsconnect_lien_json(NULL, NULL, out, sizeof(out));
    VERIF(n > 0 && strstr(out, "\"pret\":false") != NULL);

    /* Une adresse inattendue n'est jamais recopiée dans le JSON. */
    n = tsconnect_lien_json("https://x\",\"pret\":true", NULL, out, sizeof(out));
    VERIF(n > 0 && strcmp(out, "{\"pret\":false,\"raison\":\"adresse inattendue\"}") == 0);
    n = tsconnect_lien_json("http://atelier.exemple.ts.net:7443", NULL, out, sizeof(out));
    VERIF(n > 0 && strstr(out, "adresse inattendue") != NULL);

    /* Tampon trop petit : refus net. */
    VERIF(tsconnect_lien_json(url, NULL, out, 64) == -1);

    if (nb_echecs) { fprintf(stderr, "%d échec(s)\n", nb_echecs); return 1; }
    puts("test_tsconnect_lien : OK");
    return 0;
}
