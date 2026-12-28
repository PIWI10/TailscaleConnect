#include "tsconnect_lien.h"
#include "tsc_langue.h"

#include "MiniQr.h"
#include "tr_tailscale.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* L'URL vient de `tailscale status` : on n'accepte que https:// suivi de caractères de nom d'hôte. */
static int url_sure(const char *url) {
    if (strncmp(url, "https://", 8) != 0) return 0;
    for (const char *p = url + 8; *p; ++p) {
        char c = *p;
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                 c == '.' || c == '-' || c == ':';
        if (!ok) return 0;
    }
    return url[8] != '\0';
}

static int raison_json(const char *raison, char *out, size_t cap) {
    char propre[200];
    size_t j = 0;
    for (const char *p = raison ? raison : tsc_t("unknown", "inconnue"); *p && j + 1 < sizeof(propre); ++p)
        propre[j++] = (*p == '"' || *p == '\\' || (unsigned char)*p < 0x20) ? ' ' : *p;
    propre[j] = '\0';
    int n = snprintf(out, cap, "{\"pret\":false,\"raison\":\"%s\"}", propre);
    return (n < 0 || (size_t)n >= cap) ? -1 : n;
}

int tsconnect_lien_json(const char *url, const char *raison, char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    if (!url || !url[0]) return raison_json(raison, out, cap);
    if (!url_sure(url)) return raison_json(tsc_t("unexpected address", "adresse inattendue"), out, cap);
    uint8_t qr[MINIQR_BUF_LEN];
    if (!miniqr_encode((const uint8_t *)url, strlen(url), qr)) return -1;
    int taille = miniqr_getSize(qr);
    if (taille <= 0) return -1;
    int n = snprintf(out, cap, "{\"pret\":true,\"url\":\"%s\",\"taille\":%d,\"modules\":\"", url, taille);
    if (n < 0 || (size_t)n >= cap) return -1;
    size_t pos = (size_t)n;
    if (pos + (size_t)taille * (size_t)taille + 3 > cap) return -1;
    for (int y = 0; y < taille; ++y)
        for (int x = 0; x < taille; ++x) out[pos++] = miniqr_getModule(qr, x, y) ? '1' : '0';
    out[pos++] = '"';
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

/* QR en demi-blocs pour le terminal, avec la marge blanche de 4 modules qu'exigent les lecteurs. */
static void qr_terminal(const char *url) {
    uint8_t qr[MINIQR_BUF_LEN];
    if (!miniqr_encode((const uint8_t *)url, strlen(url), qr)) return;
    int t = miniqr_getSize(qr);
    const int marge = 4;
    for (int y = -marge; y < t + marge; y += 2) {
        fputs("\x1b[47;30m", stdout);
        for (int x = -marge; x < t + marge; ++x) {
            int haut = miniqr_getModule(qr, x, y);
            int bas = miniqr_getModule(qr, x, y + 1);
            fputs(haut && bas ? "█" : haut ? "▀" : bas ? "▄" : " ", stdout);
        }
        fputs("\x1b[0m\n", stdout);
    }
}

int tsconnect_lien_cli(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "lien") != 0) return -1;
    int json = 0, qr = 0;
    const char *donnee = NULL;   /* --url : encoder ce lien-là (mode démo du widget) */
    uint16_t port = TR_TS_DEFAULT_HTTPS_PORT;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0) json = 1;
        else if (strcmp(argv[i], "--qr") == 0) qr = 1;
        else if (strcmp(argv[i], "--url") == 0 && i + 1 < argc) donnee = argv[++i];
        else if (strcmp(argv[i], "--https-port") == 0 && i + 1 < argc) {
            long p = strtol(argv[++i], NULL, 10);
            if (p > 0 && p < 65536) port = (uint16_t)p;
        } else {
            fprintf(stderr, tsc_t("Usage: %s link [--json] [--qr] [--https-port N] [--url https://…]\n",
                                  "Usage : %s lien [--json] [--qr] [--https-port N] [--url https://…]\n"), argv[0]);
            return 2;
        }
    }
    tr_ts_status_t st;
    memset(&st, 0, sizeof(st));
    const char *url, *raison;
    if (donnee) {
        url = donnee;
        raison = "";
    } else {
        tr_tailscale_query(&st, port);
        url = st.running ? st.url : "";
        raison = st.error[0] ? st.error : !st.running ? tsc_t("Tailscale is not connected", "Tailscale n'est pas connecté") : tsc_t("no MagicDNS name", "nom MagicDNS absent");
    }
    if (json) {
        char sortie[8192];
        if (tsconnect_lien_json(url, raison, sortie, sizeof(sortie)) < 0) {
            puts(tsc_t("{\"pret\":false,\"raison\":\"no QR code\"}", "{\"pret\":false,\"raison\":\"QR impossible\"}"));
            return 0;
        }
        puts(sortie);
        return 0;
    }
    if (!url[0] || !url_sure(url)) {
        fprintf(stderr, tsc_t("No link: %s.\n", "Pas de lien : %s.\n"), url[0] ? tsc_t("unexpected address", "adresse inattendue") : raison);
        return 1;
    }
    puts(url);
    if (qr) qr_terminal(url);
    return 0;
}
