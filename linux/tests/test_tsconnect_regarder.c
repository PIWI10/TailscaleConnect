/* TailscaleConnect : « regarder » : adresse, choix de l'ordinateur, ordres donnés au navigateur. */
#include "tsconnect_regarder.h"

#include "tr_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

static void pair(tr_ts_status_t *st, const char *nom, const char *dns, const char *ip, const char *os, bool en_ligne) {
    tr_ts_peer_t *p = &st->peers[st->peer_count++];
    snprintf(p->hostname, sizeof(p->hostname), "%s", nom);
    snprintf(p->dns, sizeof(p->dns), "%s", dns);
    snprintf(p->ipv4, sizeof(p->ipv4), "%s", ip);
    snprintf(p->os, sizeof(p->os), "%s", os);
    p->online = en_ligne;
}

/* Les méthodes demandées, dans l'ordre : « A B C ». Chaque message doit être du JSON complet. */
static void methodes(const char *t, size_t n, char *out, size_t cap) {
    out[0] = '\0';
    for (size_t i = 0; t && i < n; i += strlen(t + i) + 1) {
        tr_jv_t *m = tr_json_parse(t + i, strlen(t + i));
        VERIF(m != NULL);
        const char *nom = tr_jv_str(tr_jv_get(m, "method"), "?");
        const char *point = strchr(nom, '.');
        size_t l = strlen(out);
        snprintf(out + l, cap - l, "%s%s", l ? " " : "", point ? point + 1 : nom);
        if (strcmp(nom, "Page.addScriptToEvaluateOnNewDocument") == 0)
            VERIF(strstr(tr_jv_str(tr_jv_get(tr_jv_get(m, "params"), "source"), ""), "session-replaced") != NULL);
        if (strcmp(nom, "Page.navigate") == 0)
            VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_get(m, "params"), "url"), ""), "https://bureau.exemple.ts.net:7443") == 0);
        tr_json_free(m);
    }
}

int main(void) {
    VERIF(tsconnect_regarder_url_valide("https://bureau.exemple.ts.net:7443"));
    static const char *const MAUVAISES[] = { NULL, "", "http://bureau:7443", "https://:7443", "https://bureau:7444", "https://bureau:7443/x",
                                             "https://moi@bureau:7443", "https://bureau:7443 --flag", "https://a:7443:7443", "file:///etc/passwd" };
    for (size_t i = 0; i < sizeof(MAUVAISES) / sizeof(MAUVAISES[0]); ++i) VERIF(!tsconnect_regarder_url_valide(MAUVAISES[i]));

    static tr_ts_status_t st;
    pair(&st, "Mon Bureau", "bureau.exemple.ts.net", "100.64.0.5", "windows", true);
    pair(&st, "Mac", "mac.exemple.ts.net", "100.64.0.6", "macOS", true);
    pair(&st, "Mac", "mac-1.exemple.ts.net", "100.64.0.7", "macOS", true);
    pair(&st, "vieux", "vieux.exemple.ts.net", "100.64.0.8", "linux", false);
    pair(&st, "telephone", "telephone.exemple.ts.net", "100.64.0.9", "android", true);
    pair(&st, "Mac\xc2\xa0mini de\xc2\xa0" "Zoé", "mini.exemple.ts.net", "100.64.0.10", "macOS", true);
    char url[300];
    VERIF(tsconnect_regarder_trouver(&st, "mac mini de Zoé", url, sizeof(url)) && strstr(url, "mini."));
    VERIF(!tsconnect_regarder_trouver(&st, "macmini de Zoé", url, sizeof(url)));
    static const char *const BUREAU[] = { "Mon Bureau", "bureau", "BUREAU", "bureau.exemple.ts.net", "100.64.0.5" };
    for (size_t i = 0; i < sizeof(BUREAU) / sizeof(BUREAU[0]); ++i)
        VERIF(tsconnect_regarder_trouver(&st, BUREAU[i], url, sizeof(url)) && strcmp(url, "https://bureau.exemple.ts.net:7443") == 0);
    VERIF(!tsconnect_regarder_trouver(&st, "Mac", url, sizeof(url)));
    VERIF(tsconnect_regarder_trouver(&st, "mac-1", url, sizeof(url)) && strstr(url, "mac-1."));
    VERIF(!tsconnect_regarder_trouver(&st, "vieux", url, sizeof(url)));
    VERIF(!tsconnect_regarder_trouver(&st, "telephone", url, sizeof(url)));
    VERIF(!tsconnect_regarder_trouver(&st, "bur", url, sizeof(url)));
    VERIF(!tsconnect_regarder_trouver(&st, "", url, sizeof(url)));
    VERIF(!tsconnect_regarder_trouver(&st, "bureau", url, 10));

    bool ouverte = false;
    size_t n = 0;
    char vues[512];
    const char *u = "https://bureau.exemple.ts.net:7443";
    char *r = tsconnect_regarder_repondre(NULL, u, &ouverte, &n);
    methodes(r, n, vues, sizeof(vues));
    VERIF(strcmp(vues, "setAutoAttach") == 0);
    free(r);
    /* La première page : le script d'abord, l'adresse ensuite. */
    r = tsconnect_regarder_repondre("{\"method\":\"Target.attachedToTarget\",\"params\":{\"sessionId\":\"S1\",\"targetInfo\":{\"type\":\"page\"}}}",
                                    u, &ouverte, &n);
    methodes(r, n, vues, sizeof(vues));
    VERIF(strcmp(vues, "enable addScriptToEvaluateOnNewDocument navigate runIfWaitingForDebugger") == 0);
    VERIF(ouverte);
    free(r);
    /* Une autre page ouverte à la main : muette aussi, et elle garde sa propre adresse. */
    r = tsconnect_regarder_repondre("{\"method\":\"Target.attachedToTarget\",\"params\":{\"sessionId\":\"S2\",\"targetInfo\":{\"type\":\"page\"}}}",
                                    u, &ouverte, &n);
    methodes(r, n, vues, sizeof(vues));
    VERIF(strcmp(vues, "enable addScriptToEvaluateOnNewDocument runIfWaitingForDebugger") == 0);
    free(r);
    r = tsconnect_regarder_repondre("{\"method\":\"Target.attachedToTarget\",\"params\":{\"sessionId\":\"S3\",\"targetInfo\":{\"type\":\"worker\"}}}",
                                    u, &ouverte, &n);
    methodes(r, n, vues, sizeof(vues));
    VERIF(strcmp(vues, "runIfWaitingForDebugger") == 0);
    free(r);
    static const char *const RIEN[] = { "", "{", "[]", "{\"id\":1,\"result\":{}}", "{\"method\":\"Page.loadEventFired\",\"params\":{}}",
                                        "{\"method\":\"Target.attachedToTarget\",\"params\":{}}" };
    for (size_t i = 0; i < sizeof(RIEN) / sizeof(RIEN[0]); ++i)
        VERIF(tsconnect_regarder_repondre(RIEN[i], u, &ouverte, &n) == NULL && n == 0);

    if (nb_echecs) { fprintf(stderr, "%d échec(s)\n", nb_echecs); return 1; }
    puts("regarder : OK");
    return 0;
}
