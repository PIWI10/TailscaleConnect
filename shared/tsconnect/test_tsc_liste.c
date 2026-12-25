/* TailscaleConnect : réécriture de garde.json, liste des appareils et historique, vérifiés à l'identique sur Linux, Windows et macOS. */
#include "tsc_liste.h"

#include "tr_json.h"
#include "tsc_garde.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    char *a = tsc_liste_autoriser(AVANT, "tablette", "nTAB", false, &r);
    VERIF(a && r == TSC_LISTE_FAITE && nb(a) == 2);
    VERIF(a && strstr(a, "\"tablette\": { \"controle\": false, \"id\": \"nTAB\" }"));
    VERIF(a && strstr(a, "\"fichier\": \"~/c.pem\"") && strstr(a, "\"duree_accord_min\": 90") && strstr(a, "[1, -2.5, null, \"é\\\"\\n\"]"));
    VERIF(a && strstr(a, "\"vieux\": false") && strstr(a, "\"note\": \"à moi\""));
    /* Changer les droits : même appareil quelle que soit la casse, l'identifiant et le reste ne bougent pas. */
    char *b = tsc_liste_autoriser(a, "TEL", "nAUTRE", false, &r);
    VERIF(b && nb(b) == 2 && strstr(b, "\"Tel\": { \"controle\": false, \"id\": \"nTEL\", \"note\": \"à moi\" }") && !strstr(b, "nAUTRE"));
    /* Un appareil écarté par « false » redevient un ajout, avec son identifiant. */
    char *c = tsc_liste_autoriser(b, "vieux", "nVIEUX", true, &r);
    VERIF(c && nb(c) == 3 && strstr(c, "\"vieux\": { \"controle\": true, \"id\": \"nVIEUX\" }"));
    char *d = tsc_liste_retirer(c, "tel", &r);
    VERIF(d && r == TSC_LISTE_FAITE && nb(d) == 2 && !strstr(d, "nTEL") && strstr(d, "\"certificat\""));
    VERIF(!tsc_liste_retirer(d, "tel", &r) && r == TSC_LISTE_INCHANGEE);
    /* Réglages abîmés : on ne les écrase pas. */
    VERIF(!tsc_liste_autoriser("{\"appareils\":", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    VERIF(!tsc_liste_autoriser("{\"appareils\":[]}", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    VERIF(!tsc_liste_retirer(NULL, "x", &r) && r == TSC_LISTE_ILLISIBLE);
    char *e = tsc_liste_autoriser("{}", "x", "", true, &r);
    VERIF(e && nb(e) == 1 && !strstr(e, "\"id\""));
    /* Réglages de départ, plusieurs ajouts, puis liste pleine. */
    char *f = tsc_liste_accord(tsc_reglages_defaut(), true);
    for (int i = 0; i < 32 && f; ++i) {
        char nom[16];
        snprintf(nom, sizeof(nom), "app%d", i);
        char *g = tsc_liste_autoriser(f, nom, "n", true, &r);
        free(f);
        f = g;
    }
    VERIF(nb(f) == 32 && !tsc_liste_autoriser(f, "trop", "n", true, &r) && r == TSC_LISTE_PLEINE);
    char *h = tsc_liste_autoriser(f, "app3", "n", false, &r);
    VERIF(nb(h) == 32);
    free(a); free(b); free(c); free(d); free(e); free(f); free(h);
}

static void confiance(void) {
    tsc_liste_t r;
    const char *j = "{\"appareils\": {\"Tel\": {\"controle\": false, \"note\": \"à moi\"}, \"pc\": true, \"fixe\": {\"id\": \"nFIXE\"}, \"vide\": {\"id\": \"\"}}, \"duree_accord_min\": 90}";
    /* Les droits et le reste ne bougent pas ; l'identifiant est écrit s'il manque, jamais remplacé. */
    char *a = tsc_liste_confiance(j, "tel", "nTEL", true, &r);
    VERIF(a && r == TSC_LISTE_FAITE && strstr(a, "\"Tel\": { \"controle\": false, \"note\": \"à moi\", \"id\": \"nTEL\", \"sans_demander\": true }") && strstr(a, "\"duree_accord_min\": 90"));
    char *b = tsc_liste_confiance(a, "FIXE", "nAUTRE", true, &r);
    VERIF(b && strstr(b, "\"fixe\": { \"controle\": true, \"id\": \"nFIXE\", \"sans_demander\": true }") && !strstr(b, "nAUTRE"));
    char *c = tsc_liste_confiance(b, "pc", "nPC", true, &r);
    VERIF(c && strstr(c, "\"pc\": { \"controle\": true, \"id\": \"nPC\", \"sans_demander\": true }"));
    char *d = tsc_liste_confiance(c, "vide", "nVIDE", true, &r);
    VERIF(d && strstr(d, "\"vide\": { \"controle\": true, \"id\": \"nVIDE\", \"sans_demander\": true }"));
    /* Changer les droits garde la confiance ; la retirer garde les droits. */
    char *e = tsc_liste_autoriser(d, "tel", "", true, &r);
    VERIF(e && strstr(e, "\"Tel\": { \"controle\": true, \"note\": \"à moi\", \"id\": \"nTEL\", \"sans_demander\": true }"));
    char *f = tsc_liste_confiance(e, "tel", NULL, false, &r);
    VERIF(f && strstr(f, "\"Tel\": { \"controle\": true, \"note\": \"à moi\", \"id\": \"nTEL\" }"));
    /* Pas sur la liste, ou écarté : rien n'est ajouté. */
    VERIF(!tsc_liste_confiance(f, "inconnu", "n", true, &r) && r == TSC_LISTE_INCHANGEE);
    VERIF(!tsc_liste_confiance("{\"appareils\":{\"x\":false}}", "x", "n", true, &r) && r == TSC_LISTE_INCHANGEE);
    VERIF(!tsc_liste_confiance("{\"appareils\":", "x", "n", true, &r) && r == TSC_LISTE_ILLISIBLE);
    char *l = tsc_liste_json("{\"appareils\":{\"a\":{\"id\":\"n\",\"sans_demander\":true},\"b\":{\"sans_demander\":true}}}", NULL, 0);
    VERIF(l && strstr(l, "\"nom\":\"a\"") && strstr(l, "\"sans_demander\":true") && strstr(strstr(l, "\"nom\":\"b\""), "\"sans_demander\":false"));
    /* Le PC ne demande à personne : la liste le dit, et le réglage se change seul. */
    char *m = tsc_liste_json("{\"appareils\":{\"a\":true},\"accord_sur_le_pc\":false}", NULL, 0);
    VERIF(m && strstr(m, "\"sans_demander\":true"));
    char *n = tsc_liste_accord("{\"accord_sur_le_pc\": false, \"appareils\": {\"a\": true}, \"autre\": 3}", true);
    VERIF(n && strstr(n, "\"accord_sur_le_pc\": true") && strstr(n, "\"a\": true") && strstr(n, "\"autre\": 3") && nb(n) == 1);
    char *o = tsc_liste_accord("{}", true), *q = tsc_liste_accord("{\"x\":1}", false);
    VERIF(o && strstr(o, "{\n  \"accord_sur_le_pc\": true\n}") && q && strstr(q, "\"x\": 1,\n  \"accord_sur_le_pc\": false"));
    VERIF(!tsc_liste_accord("[1]", true) && !tsc_liste_accord(NULL, true));
    free(a); free(b); free(c); free(d); free(e); free(f); free(l); free(m); free(n); free(o); free(q);
}

static void liste(void) {
    tsc_pair_t pairs[2];
    tsc_pair_remplir(&pairs[0], "tel.exemple.ts.net.", "nTEL", "android", "100.64.0.9", true);
    tsc_pair_remplir(&pairs[1], "nas.exemple.ts.net.", "nNAS", "linux", "100.64.0.2", false);
    char *j = tsc_liste_json("{\"appareils\":{\"TEL\":{\"controle\":\"oui\"},\"parti\":true,\"non\":null}}", pairs, 2);
    tr_jv_t *r = tr_json_parse(j, strlen(j));
    const tr_jv_t *l = tr_jv_get(r, "appareils");
    VERIF(tr_jv_len(l) == 3);
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 0), "nom"), ""), "TEL") == 0 && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 0), "controle"), true));
    VERIF(tr_jv_bool(tr_jv_get(tr_jv_at(l, 1), "autorise"), false) && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 1), "connu"), true));
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 2), "nom"), ""), "nas") == 0 && !tr_jv_bool(tr_jv_get(tr_jv_at(l, 2), "autorise"), true));
    tr_json_free(r);
    free(j);
    j = tsc_liste_json(NULL, NULL, 0);
    VERIF(j && strcmp(j, "{\"appareils\":[]}") == 0);
    free(j);
}

static void historique(void) {
    char *j = tsc_historique_json(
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
    j = tsc_historique_json(gros, 50);
    r = j ? tr_json_parse(j, strlen(j)) : NULL;
    l = tr_jv_get(r, "evenements");
    VERIF(tr_jv_len(l) == 3);
    VERIF(tr_jv_i64(tr_jv_get(tr_jv_at(l, 0), "fois"), 0) == 19 && strstr(tr_jv_str(tr_jv_get(tr_jv_at(l, 0), "quand"), ""), "24T10:39"));
    VERIF(strcmp(tr_jv_str(tr_jv_get(tr_jv_at(l, 1), "genre"), ""), "session") == 0 && tr_jv_i64(tr_jv_get(tr_jv_at(l, 2), "fois"), 0) == 20);
    tr_json_free(r);
    free(j);
    j = tsc_historique_json(NULL, 5);
    VERIF(j && strcmp(j, "{\"evenements\":[]}") == 0);
    free(j);
}

/* Les actions des commandes et des menus, d'un bout à l'autre. */
static void changer(void) {
    tsc_pair_t t[4];
    tsc_pair_remplir(&t[0], "tel.exemple.ts.net", "nTEL", "android", "100.64.0.9", true);
    tsc_pair_remplir(&t[1], "nas.exemple.ts.net", "nNAS", "linux", "100.64.0.2", true);
    tsc_pair_remplir(&t[2], "jumeau.exemple.ts.net", "nA", "linux", "100.64.0.3", true);
    tsc_pair_remplir(&t[3], "jumeau.exemple.ts.net", "nB", "linux", "100.64.0.4", true);
    tsc_changement_t r;
    char m[256];
    char *a = tsc_liste_changer(NULL, NULL, t, 4, "tel", "autoriser", &r);
    VERIF(a && r == TSC_CHG_FAIT && strstr(a, "\"tel\": { \"controle\": true, \"id\": \"nTEL\" }") && strstr(a, "\"accord_sur_le_pc\": true"));
    char *b = tsc_liste_changer(a, NULL, t, 4, "nas", "regarder", &r);
    VERIF(b && nb(b) == 2 && strstr(b, "\"nas\": { \"controle\": false, \"id\": \"nNAS\" }"));
    char *c = tsc_liste_changer(b, NULL, t, 4, "TEL", "toujours", &r);
    VERIF(c && strstr(c, "\"sans_demander\": true"));
    char *d = tsc_liste_changer(c, NULL, NULL, 0, "tel", "demander", &r);
    VERIF(d && !strstr(d, "sans_demander") && nb(d) == 2);
    char *e = tsc_liste_changer(d, NULL, NULL, 0, "nas", "retirer", &r);
    VERIF(e && nb(e) == 1 && !strstr(e, "nNAS"));
    /* Refus : rien n'est rendu, et la raison est la bonne. */
    #define REFUS(json, emp, p, n, nom, action, raison) do { char *x = tsc_liste_changer(json, emp, p, n, nom, action, &r); VERIF(!x && r == raison); free(x); } while (0)
    REFUS(a, NULL, t, 4, "inconnu", "autoriser", TSC_CHG_PAS_SUR_LE_TAILNET);
    REFUS(a, NULL, t, 4, "jumeau", "autoriser", TSC_CHG_PAS_SUR_LE_TAILNET);
    REFUS(a, NULL, NULL, 0, "nas", "autoriser", TSC_CHG_SANS_TAILSCALE);
    REFUS(a, NULL, t, 4, "nas", "toujours", TSC_CHG_PAS_SUR_LA_LISTE);
    REFUS(a, NULL, t, 4, "nas", "retirer", TSC_CHG_PAS_SUR_LA_LISTE);
    REFUS(a, NULL, t, 4, "tel", "tout", TSC_CHG_NOM);
    REFUS(a, NULL, t, 4, "tel\"", "autoriser", TSC_CHG_NOM);
    REFUS(a, NULL, t, 4, "-tel", "autoriser", TSC_CHG_NOM);
    REFUS(a, NULL, t, 4, NULL, "retirer", TSC_CHG_NOM);
    REFUS("{\"appareils\":", NULL, t, 4, "tel", "retirer", TSC_CHG_ILLISIBLE);
    REFUS("{\"appareils\":{\"LAN-1-2-3-4\":true}}", NULL, t, 4, "LAN-1-2-3-4", "toujours", TSC_CHG_RESEAU_LOCAL);
    /* Sans identifiant écrit : l'empreinte épinglée d'abord, puis le tailnet ; empreintes abîmées, rien. */
    const char *nu = "{\"appareils\":{\"tel\":true,\"nas\":true,\"parti\":true,\"lan-1-2-3-4\":true},\"accord_sur_le_pc\":false}";
    char *f = tsc_liste_changer(nu, "{\"tel\":\"nEPINGLE\"}", t, 4, "tel", "toujours", &r);
    VERIF(f && strstr(f, "nEPINGLE") && !strstr(f, "nTEL"));
    REFUS(nu, "", t, 4, "tel", "toujours", TSC_CHG_SANS_ID);
    REFUS(nu, NULL, t, 4, "parti", "toujours", TSC_CHG_SANS_ID);
    /* Partant d'un PC qui ne demande à personne : lui seul redemande, les autres entrent toujours, sauf ceux qu'on ne sait pas reconnaître. */
    char *g = tsc_liste_changer(nu, NULL, t, 4, "tel", "demander", &r);
    char *l = tsc_liste_json(g, t, 4);
    VERIF(g && l && strstr(g, "\"accord_sur_le_pc\": true") && strstr(g, "\"id\": \"nNAS\"") && strstr(strstr(l, "\"nom\":\"nas\""), "\"sans_demander\":true"));
    VERIF(l && strstr(strstr(l, "\"nom\":\"tel\""), "\"sans_demander\":false") && g && strstr(g, "\"parti\": true") && strstr(g, "\"lan-1-2-3-4\": true"));
    tsc_changement_message(TSC_CHG_PAS_SUR_LA_LISTE, "nas", "retirer", m, sizeof(m));
    VERIF(strcmp(m, "« nas » n'est pas sur la liste.") == 0);
    tsc_changement_message(TSC_CHG_FAIT, "%s%n", "toujours", m, sizeof(m));
    VERIF(strncmp(m, "%s%n : toujours accepté", 24) == 0);
    /* Un nom trop long n'est pas raccourci. */
    char longue[80];
    memset(longue, 'a', 70); longue[70] = '\0';
    tsc_pair_remplir(&t[0], longue, longue, NULL, NULL, true);
    VERIF(!t[0].nom[0] && !t[0].id[0] && !t[0].os[0]);
    free(a); free(b); free(c); free(d); free(e); free(f); free(g); free(l);
}

int main(void) {
    ecriture();
    confiance();
    liste();
    historique();
    changer();
    if (nb_echecs) fprintf(stderr, "%d échec(s)\n", nb_echecs);
    else puts("tsc_liste : tout passe");
    return nb_echecs != 0;
}
