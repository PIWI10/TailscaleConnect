/* TailscaleConnect : réécriture de garde.json, liste des appareils et historique. */
#include "tsconnect_fichiers.h"
#include "tsconnect_reglages.h"

#include "tr_json.h"
#include "tsc_garde.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

static const char AVANT[] =
    "{ \"certificat\": { \"fichier\": \"~/c.pem\", \"cle\": \"~/k.pem\" }, \"appareils\": { \"Tel\": { \"controle\": true, \"id\": \"nTEL\", \"note\": \"à moi\" },"
    " \"vieux\": false }, \"duree_accord_min\": 90, \"inconnu\": [1, -2.5, null, \"é\\\"\\n\"], \"reseau_local\": false }";

static int nb(const char *json) {
    tsc_garde_t *g = tsc_garde_creer();
    int n = json && tsc_garde_regler(g, json, strlen(json)) ? tsc_garde_nb_appareils(g) : -1;
    tsc_garde_detruire(g);
    return n;
}

static void ecriture(void) {
    tsc_liste_t r;
    char *a = tsconnect_reglages_autoriser(AVANT, "tablette", "nTAB", false, &r);
    VERIF(a && r == TSC_LISTE_FAITE && nb(a) == 2);
    VERIF(a && strstr(a, "\"tablette\": { \"controle\": false, \"id\": \"nTAB\" }"));
    VERIF(a && strstr(a, "\"fichier\": \"~/c.pem\"") && strstr(a, "\"duree_accord_min\": 90") && strstr(a, "[1, -2.5, null, \"é\\\"\\n\"]"));
    VERIF(a && strstr(a, "\"vieux\": false") && strstr(a, "\"note\": \"à moi\""));
    /* Changer les droits : même appareil quelle que soit la casse, l'identifiant et le reste ne bougent pas. */
    char *b = tsconnect_reglages_autoriser(a, "TEL", "nAUTRE", false, &r);
    VERIF(b && nb(b) == 2 && strstr(b, "\"Tel\": { \"controle\": false, \"id\": \"nTEL\", \"note\": \"à moi\" }") && !strstr(b, "nAUTRE"));
    /* Un appareil écarté par « false » redevient un ajout, avec son identifiant. */
    char *c = tsconnect_reglages_autoriser(b, "vieux", "nVIEUX", true, &r);
    VERIF(c && nb(c) == 3 && strstr(c, "\"vieux\": { \"controle\": true, \"id\": \"nVIEUX\" }"));
    char *d = tsconnect_reglages_retirer(c, "tel", &r);
    VERIF(d && r == TSC_LISTE_FAITE && nb(d) == 2 && !strstr(d, "nTEL") && strstr(d, "\"certificat\""));
    VERIF(!tsconnect_reglages_retirer(d, "tel", &r) && r == TSC_LISTE_INCHANGEE);
    /* Réglages abîmés : on ne les écrase pas. */
    VERIF(!tsconnect_reglages_autoriser("{\"appareils\":", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    VERIF(!tsconnect_reglages_autoriser("{\"appareils\":[]}", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    VERIF(!tsconnect_reglages_retirer(NULL, "x", &r) && r == TSC_LISTE_ILLISIBLE);
    char *e = tsconnect_reglages_autoriser("{}", "x", "", true, &r);
    VERIF(e && nb(e) == 1 && !strstr(e, "\"id\""));
    /* Réglages de départ, plusieurs ajouts, puis liste pleine. */
    char *f = strdup(tsc_reglages_defaut());
    for (int i = 0; i < 32 && f; ++i) {
        char nom[16];
        snprintf(nom, sizeof(nom), "app%d", i);
        char *g = tsconnect_reglages_autoriser(f, nom, "n", true, &r);
        free(f);
        f = g;
    }
    VERIF(nb(f) == 32 && !tsconnect_reglages_autoriser(f, "trop", "n", true, &r) && r == TSC_LISTE_PLEINE);
    char *h = tsconnect_reglages_autoriser(f, "app3", "n", false, &r);
    VERIF(nb(h) == 32);
    free(a); free(b); free(c); free(d); free(e); free(f); free(h);
}

static void confiance(void) {
    tsc_liste_t r;
    const char *j = "{\"appareils\": {\"Tel\": {\"controle\": false, \"note\": \"à moi\"}, \"pc\": true, \"fixe\": {\"id\": \"nFIXE\"}, \"vide\": {\"id\": \"\"}}, \"duree_accord_min\": 90}";
    /* Les droits et le reste ne bougent pas ; l'identifiant est écrit s'il manque, jamais remplacé. */
    char *a = tsconnect_reglages_confiance(j, "tel", "nTEL", true, &r);
    VERIF(a && r == TSC_LISTE_FAITE && strstr(a, "\"Tel\": { \"controle\": false, \"note\": \"à moi\", \"id\": \"nTEL\", \"sans_demander\": true }") && strstr(a, "\"duree_accord_min\": 90"));
    char *b = tsconnect_reglages_confiance(a, "FIXE", "nAUTRE", true, &r);
    VERIF(b && strstr(b, "\"fixe\": { \"controle\": true, \"id\": \"nFIXE\", \"sans_demander\": true }") && !strstr(b, "nAUTRE"));
    char *c = tsconnect_reglages_confiance(b, "pc", "nPC", true, &r);
    VERIF(c && strstr(c, "\"pc\": { \"controle\": true, \"id\": \"nPC\", \"sans_demander\": true }"));
    char *d = tsconnect_reglages_confiance(c, "vide", "nVIDE", true, &r);
    VERIF(d && strstr(d, "\"vide\": { \"controle\": true, \"id\": \"nVIDE\", \"sans_demander\": true }"));
    /* Changer les droits garde la confiance ; la retirer garde les droits. */
    char *e = tsconnect_reglages_autoriser(d, "tel", "", true, &r);
    VERIF(e && strstr(e, "\"Tel\": { \"controle\": true, \"note\": \"à moi\", \"id\": \"nTEL\", \"sans_demander\": true }"));
    char *f = tsconnect_reglages_confiance(e, "tel", NULL, false, &r);
    VERIF(f && strstr(f, "\"Tel\": { \"controle\": true, \"note\": \"à moi\", \"id\": \"nTEL\" }"));
    /* Pas sur la liste, ou écarté : rien n'est ajouté. */
    VERIF(!tsconnect_reglages_confiance(f, "inconnu", "n", true, &r) && r == TSC_LISTE_INCHANGEE);
    VERIF(!tsconnect_reglages_confiance("{\"appareils\":{\"x\":false}}", "x", "n", true, &r) && r == TSC_LISTE_INCHANGEE);
    VERIF(!tsconnect_reglages_confiance("{\"appareils\":", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    char *l = tsconnect_liste_json("{\"appareils\":{\"a\":{\"id\":\"n\",\"sans_demander\":true},\"b\":{\"sans_demander\":true}}}", NULL);
    VERIF(l && strstr(l, "\"nom\":\"a\"") && strstr(l, "\"sans_demander\":true") && strstr(strstr(l, "\"nom\":\"b\""), "\"sans_demander\":false"));
    /* Le PC ne demande à personne : la liste le dit, et le réglage se change seul. */
    char *m = tsconnect_liste_json("{\"appareils\":{\"a\":true},\"accord_sur_le_pc\":false}", NULL);
    VERIF(m && strstr(m, "\"sans_demander\":true"));
    char *n = tsconnect_reglages_accord("{\"accord_sur_le_pc\": false, \"appareils\": {\"a\": true}, \"autre\": 3}", true);
    VERIF(n && strstr(n, "\"accord_sur_le_pc\": true") && strstr(n, "\"a\": true") && strstr(n, "\"autre\": 3") && nb(n) == 1);
    char *o = tsconnect_reglages_accord("{}", true), *q = tsconnect_reglages_accord("{\"x\":1}", false);
    VERIF(o && strstr(o, "{\n  \"accord_sur_le_pc\": true\n}") && q && strstr(q, "\"x\": 1,\n  \"accord_sur_le_pc\": false"));
    VERIF(!tsconnect_reglages_accord("[1]", true) && !tsconnect_reglages_accord(NULL, true));
    free(a); free(b); free(c); free(d); free(e); free(f); free(l); free(m); free(n); free(o); free(q);
}

static void liste(void) {
    static tr_ts_status_t st;
    snprintf(st.peers[0].dns, sizeof(st.peers[0].dns), "tel.exemple.ts.net");
    snprintf(st.peers[0].os, sizeof(st.peers[0].os), "android");
    st.peers[0].online = true;
    snprintf(st.peers[1].dns, sizeof(st.peers[1].dns), "nas.exemple.ts.net");
    st.peer_count = 2;
    char *j = tsconnect_liste_json("{\"appareils\":{\"TEL\":{\"controle\":\"oui\"},\"parti\":true,\"non\":null}}", &st);
    tr_jv_t *r = tr_json_parse(j, strlen(j));
    const tr_jv_t *l = tr_jv_get(r, "appareils");
    VERIF(tr_jv_len(l) == 3);
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 0), "nom"), ""), "TEL") == 0 && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 0), "controle"), true));
    VERIF(tr_jv_bool(tr_jv_get(tr_jv_at(l, 1), "autorise"), false) && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 1), "connu"), true));
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 2), "nom"), ""), "nas") == 0 && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 2), "autorise"), true));
    tr_json_free(r);
    free(j);
    j = tsconnect_liste_json(NULL, NULL);
    VERIF(j && strcmp(j, "{\"appareils\":[]}") == 0);
    free(j);
}

static void historique(void) {
    char *j = tsconnect_historique_json(
        "coupé\"}\n"
        "{\"quand\":\"2026-12-24T10:00:00+0100\",\"evenement\":\"session_ouverte\",\"appareil\":\"tel\",\"ip\":\"100.64.0.9\"}\n"
        "{\"quand\":\"2026-12-24T10:10:05+0100\",\"evenement\":\"session_fermee\",\"appareil\":\"tel\",\"ip\":\"100.64.0.9\"}\n"
        "{\"quand\":\"2026-12-24T11:00:00+0100\",\"evenement\":\"session_ouverte\",\"appareil\":\"tel\",\"ip\":\"100.64.0.9\"}\n"
        "{\"quand\":\"2026-12-24T12:00:00+0100\",\"evenement\":\"demarrage\",\"appareil\":\"ce PC\"}\n"
        "{\"quand\":\"2026-12-24T12:01:00+0100\",\"evenement\":\"refuse_inconnu\",\"appareil\":\"<b>nas</b>\",\"ip\":\"100.64.0.2\",\"detail\":\"/\"}\n"
        "{\"quand\":\"2026-12-24T12:02:00+0100\",\"evenement\":\"session_ouverte\",\"appareil\":\"tel\",\"ip\":\"100.64.0.9\"}\n", 10);
    tr_jv_t *r = j ? tr_json_parse(j, strlen(j)) : NULL;
    const tr_jv_t *l = tr_jv_get(r, "evenements");
    VERIF(tr_jv_len(l) == 4);
    VERIF(tr_jv_bool(tr_jv_get(tr_jv_at(l, 0), "en_cours"), false));
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 1), "genre"), ""), "refus") == 0);
    VERIF(!tr_jv_bool(tr_jv_get(tr_jv_at(l, 2), "en_cours"), true) && !tr_jv_get(tr_jv_at(l, 2), "duree_s"));
    VERIF(tr_jv_i64(tr_jv_get(tr_jv_at(l, 3), "duree_s"), 0) == 605);
    tr_json_free(r);
    free(j);
    /* Un refus répété compte pour une ligne par jour, à sa dernière heure ; les autres événements ne bougent pas. */
    char gros[8192] = "", ligne[200];
    for (int i = 0; i < 40; ++i) {
        snprintf(ligne, sizeof(ligne), "{\"quand\":\"2026-12-%02dT10:%02d:00+0100\",\"evenement\":\"%s\",\"appareil\":\"%s\",\"ip\":\"100.64.0.2\"}\n",
                 i < 20 ? 23 : 24, i, i == 30 ? "session_ouverte" : "refuse_inconnu", i == 30 ? "tel" : "nas");
        strcat(gros, ligne);
    }
    j = tsconnect_historique_json(gros, 50);
    r = j ? tr_json_parse(j, strlen(j)) : NULL;
    l = tr_jv_get(r, "evenements");
    VERIF(tr_jv_len(l) == 3);
    VERIF(tr_jv_i64(tr_jv_get(tr_jv_at(l, 0), "fois"), 0) == 19 && strstr(tr_jv_str(tr_jv_get(tr_jv_at(l, 0), "quand"), ""), "24T10:39"));
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 1), "genre"), ""), "session") == 0 && tr_jv_i64(tr_jv_get(tr_jv_at(l, 2), "fois"), 0) == 20);
    tr_json_free(r);
    free(j);
    j = tsconnect_historique_json(NULL, 5);
    VERIF(j && strcmp(j, "{\"evenements\":[]}") == 0);
    free(j);
}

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
    ecriture();
    confiance();
    liste();
    historique();
    fichiers();
    if (nb_echecs) return 1;
    puts("test_tsconnect_reglages : OK");
    return 0;
}
