/* TailscaleConnect : les décisions de la garde, vérifiées à l'identique sur Linux, Windows et macOS. */
#include "tsc_garde.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int echecs = 0, faits = 0;
#define VERIFIE(c) do { faits++; if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); echecs++; } } while (0)

static char dernier[64];
static int nb_evenements;
static void noter(void *d, const char *e, const char *a, const char *ip, const char *detail) {
    (void)d; (void)a; (void)ip; (void)detail;
    snprintf(dernier, sizeof(dernier), "%s", e);
    nb_evenements++;
}

static const char REGLAGES[] =
    "{\"appareils\":{\"Tel\":{\"controle\":true},\"tablette\":{\"controle\":false},\"fixe\":{\"id\":\"nFIXE\"}}}";

static tsc_garde_t *neuve(const char *json) {
    tsc_garde_t *g = tsc_garde_creer();
    tsc_garde_journal(g, noter, NULL);
    if (json) VERIFIE(tsc_garde_regler(g, json, strlen(json)));
    return g;
}

static tsc_appelant_t tel = { "100.64.0.9", "tel.exemple.ts.net.", "nTEL", false };
static tsc_appelant_t tel6 = { "fd7a:115c:a1e0::9", "tel.exemple.ts.net.", "nTEL", false };
static tsc_appelant_t tablette = { "100.64.0.10", "tablette.exemple.ts.net", "nTAB", false };
static tsc_appelant_t nas = { "100.64.0.11", "nas.exemple.ts.net", "nNAS", false };

static tsc_verdict_t v(tsc_garde_t *g, uint64_t t, const tsc_appelant_t *q, const char *m, const char *c) {
    return tsc_garde_examiner(g, t, q, m, c).verdict;
}

static void accorder(tsc_garde_t *g, uint64_t t, const tsc_appelant_t *q) {
    VERIFIE(v(g, t, q, "GET", "/") == TSC_ATTENDRE);
    VERIFIE(tsc_garde_repondre(g, t, q->ip, true, "test"));
    VERIFIE(v(g, t, q, "GET", "/") == TSC_LAISSER);
}

static void fermee_par_defaut(void) {
    tsc_garde_t *g = neuve(NULL);                              /* aucun réglage lu */
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_REFUSER);
    VERIFIE(v(g, 1, &tel, "GET", "/app.js") == TSC_REFUSER);
    VERIFIE(!tsc_garde_reseau_local(g) && !tsc_garde_verifier_maj(g));
    const char *d = tsc_reglages_defaut();
    VERIFIE(tsc_garde_regler(g, d, strlen(d)) && tsc_garde_nb_appareils(g) == 0);
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_REFUSER);
    /* Fichier abîmé : les réglages d'avant restent. */
    VERIFIE(tsc_garde_regler(g, REGLAGES, strlen(REGLAGES)) && tsc_garde_nb_appareils(g) == 3);
    VERIFIE(!tsc_garde_regler(g, "{\"appareils\":", 13) && !tsc_garde_regler(g, "[]", 2) && !tsc_garde_regler(g, NULL, 0));
    VERIFIE(tsc_garde_nb_appareils(g) == 3);
    tsc_garde_detruire(g);
}

static void reglages_douteux(void) {
    tsc_garde_t *g = neuve("{\"appareils\":{\"tel\":false,\"nas\":null,\"tablette\":{\"controle\":\"true\"}},"
                           "\"accord_sur_le_pc\":\"non\",\"duree_accord_min\":-5,\"reseau_local\":\"true\"}");
    VERIFIE(tsc_garde_nb_appareils(g) == 1);                   /* false et null retirent l'appareil */
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_REFUSER && v(g, 1, &nas, "GET", "/") == TSC_REFUSER);
    tsc_decision_t d = tsc_garde_examiner(g, 1, &tablette, "GET", "/");
    VERIFIE(d.verdict == TSC_ATTENDRE && !d.controle);         /* « "true" » n'est pas true ; l'accord reste demandé */
    VERIFIE(!tsc_garde_reseau_local(g));
    tsc_garde_detruire(g);
    char long_[400];
    snprintf(long_, sizeof(long_), "{\"appareils\":{\"%0100d\":{}}}", 7);
    g = neuve(long_);
    VERIFIE(tsc_garde_nb_appareils(g) == 0);                   /* jamais raccourci */
    tsc_garde_detruire(g);
}

static void identite(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    VERIFIE(v(g, 1, &nas, "GET", "/") == TSC_REFUSER && strcmp(dernier, "refuse_inconnu") == 0);
    int n = nb_evenements;
    VERIFIE(v(g, 2, &nas, "GET", "/") == TSC_REFUSER && nb_evenements == n);          /* pas de répétition */
    VERIFIE(v(g, 70000, &nas, "GET", "/") == TSC_REFUSER && nb_evenements == n + 1);
    tsc_appelant_t sans_id = tel, sans_nom = tel, sans_ip = tel;
    sans_id.id = ""; sans_nom.nom = NULL; sans_ip.ip = "";
    VERIFIE(v(g, 1, &sans_id, "GET", "/") == TSC_REFUSER && v(g, 1, &sans_nom, "GET", "/") == TSC_REFUSER);
    VERIFIE(v(g, 1, &sans_ip, "GET", "/") == TSC_REFUSER && v(g, 1, NULL, "GET", "/") == TSC_REFUSER);
    /* Premier contact : épinglé. Un autre appareil du même nom est refusé, même après. */
    accorder(g, 100, &tel);
    char *e = tsc_garde_empreintes_a_ecrire(g);
    VERIFIE(e && strstr(e, "\"tel\":\"nTEL\""));
    VERIFIE(tsc_garde_empreintes_a_ecrire(g) == NULL);
    tsc_appelant_t faux = { "100.64.0.66", "tel.exemple.ts.net", "nFAUX", false };
    VERIFIE(v(g, 200, &faux, "GET", "/") == TSC_REFUSER && strcmp(dernier, "empreinte_differente") == 0);
    tsc_garde_detruire(g);
    g = neuve(REGLAGES);                                        /* après une relance */
    tsc_garde_lire_empreintes(g, e, strlen(e));
    VERIFIE(v(g, 1, &faux, "GET", "/") == TSC_REFUSER && v(g, 1, &tel, "GET", "/") == TSC_ATTENDRE);
    tsc_liberer(e);
    /* Identifiant imposé dans garde.json. */
    tsc_appelant_t fixe = { "100.64.0.12", "FIXE.exemple.ts.net", "nFIXE", false }, imposteur = fixe;
    imposteur.ip = "100.64.0.13"; imposteur.id = "nX";
    VERIFIE(v(g, 1, &imposteur, "GET", "/") == TSC_REFUSER && v(g, 1, &fixe, "GET", "/") == TSC_ATTENDRE);
    /* Identité introuvable un instant : refus, mais l'accord n'est pas perdu. */
    accorder(g, 100, &tel);
    VERIFIE(v(g, 101, &sans_nom, "GET", "/") == TSC_REFUSER && v(g, 102, &tel, "GET", "/") == TSC_LAISSER);
    VERIFIE(!tsc_garde_regarder_seulement(g, tel.ip));
    /* L'adresse d'un appareil accepté passe à un autre appareil de la liste : à redemander. */
    tsc_appelant_t repris = tablette; repris.ip = tel.ip;
    VERIFIE(v(g, 103, &repris, "GET", "/") == TSC_ATTENDRE && tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_detruire(g);
}

static void accord(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    tsc_decision_t d = tsc_garde_examiner(g, 1000, &tel, "GET", "/");
    VERIFIE(d.verdict == TSC_ATTENDRE && d.demander && d.controle && strcmp(d.nom, "tel") == 0);
    d = tsc_garde_examiner(g, 1001, &tel, "GET", "/api/status");
    VERIFIE(d.verdict == TSC_ATTENDRE && !d.demander);          /* une seule fenêtre */
    VERIFIE(tsc_garde_etat(g, 1002, tel.ip) == TSC_EN_ATTENTE);
    VERIFIE(v(g, 1003, &tel, "GET", "/app.js") == TSC_LAISSER); /* le code de la page seulement */
    VERIFIE(tsc_garde_repondre(g, 2000, tel.ip, true, "test") && !tsc_garde_repondre(g, 2000, tel.ip, false, "test"));
    VERIFIE(v(g, 2001, &tel, "POST", "/api/offer") == TSC_LAISSER);
    VERIFIE(v(g, 2000 + 240 * 60000ULL - 1, &tel, "GET", "/") == TSC_LAISSER);
    VERIFIE(v(g, 2000 + 240 * 60000ULL, &tel, "GET", "/") == TSC_ATTENDRE);           /* l'accord expire */
    uint64_t t = 100000000;
    VERIFIE(tsc_garde_repondre_nom(g, t, "TEL", true, "commande") == 0);              /* rien en attente : rien d'accordé */
    VERIFIE(v(g, t, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_repondre_nom(g, t, "TEL", false, "commande") == 1);
    VERIFIE(v(g, t + 1, &tel, "GET", "/") == TSC_REFUSER && v(g, t + TSC_DUREE_REFUS_MS, &tel, "GET", "/") == TSC_ATTENDRE);
    t += 1000000;
    VERIFIE(v(g, t, &tel, "GET", "/") == TSC_ATTENDRE);
    tsc_garde_sans_reponse(g, t + 1, tel.ip);
    VERIFIE(tsc_garde_etat(g, t + 2, tel.ip) == TSC_AUCUN && strcmp(dernier, "sans_reponse") == 0);
    VERIFIE(v(g, t + 3, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_etat(g, t + 3 + TSC_ATTENTE_ACCORD_MS, tel.ip) == TSC_AUCUN);
    VERIFIE(!tsc_garde_repondre(g, t + 4 + TSC_ATTENTE_ACCORD_MS, tel.ip, true, "test"));   /* réponse trop tardive */
    VERIFIE(tsc_garde_etat(g, t, "100.64.0.200") == TSC_AUCUN && tsc_garde_etat(g, t, NULL) == TSC_AUCUN);
    tsc_garde_detruire(g);
    g = neuve("{\"appareils\":{\"tel\":{}},\"accord_sur_le_pc\":false}");
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER && v(g, 1, &nas, "GET", "/") == TSC_REFUSER);
    tsc_garde_detruire(g);
}

static void deux_adresses(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    VERIFIE(tsc_garde_examiner(g, 1, &tel, "GET", "/").demander);
    tsc_decision_t d = tsc_garde_examiner(g, 2, &tel6, "GET", "/");
    VERIFIE(d.verdict == TSC_ATTENDRE && !d.demander);
    VERIFIE(tsc_garde_repondre_nom(g, 3, "tel", true, "commande") == 1);
    VERIFIE(v(g, 4, &tel, "GET", "/") == TSC_LAISSER && v(g, 4, &tel6, "GET", "/") == TSC_LAISSER);
    tsc_garde_couper(g, 5, 1);
    VERIFIE(v(g, 6, &tel, "GET", "/") == TSC_REFUSER && v(g, 6, &tel6, "GET", "/") == TSC_REFUSER);
    /* Même nom mais autre identifiant : pas le même appareil. */
    tsc_appelant_t faux6 = tel6; faux6.id = "nFAUX"; faux6.ip = "fd7a:115c:a1e0::66";
    VERIFIE(v(g, 7, &faux6, "GET", "/") == TSC_REFUSER);
    tsc_garde_detruire(g);
}

static void routes(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    static const char *const PAGE[] = { "/app.js", "/style.css", "/icon.svg", "/icon-180.png", "/viewer.webmanifest", "/i18n/fr.json" };
    static const char *const PRIVE[] = { "/", "/index.html", "/display/DP-1", "/display/x.js", "/api/status", "/api/x.js", "/T/abc.js",
                                         "//app.js", "/../secret.js", "/%2e%2e/x.js", "/a\\b.js", "/SKILL.md", "/i18n/../x.json", "" };
    for (size_t i = 0; i < sizeof(PAGE) / sizeof(PAGE[0]); ++i) VERIFIE(v(g, 1, &tel, "GET", PAGE[i]) == TSC_LAISSER);
    for (size_t i = 0; i < sizeof(PRIVE) / sizeof(PRIVE[0]); ++i) VERIFIE(v(g, 1, &tel, "GET", PRIVE[i]) == TSC_ATTENDRE);
    VERIFIE(v(g, 1, &tel, "POST", "/app.js") == TSC_ATTENDRE);
    accorder(g, 2, &tel);
    accorder(g, 2, &tablette);
    /* Réservé au PC, même pour un appareil accepté qui a le contrôle. */
    static const char *const PC[] = { "/api/update/install", "/api/update/check", "/api/update", "/api/settings", "/api/direct",
                                      "/api/peers", "/api/tailscaleconnect/etat", "/api/tailscaleconnect/decision" };
    for (size_t i = 0; i < sizeof(PC) / sizeof(PC[0]); ++i) {
        VERIFIE(v(g, 3, &tel, "POST", PC[i]) == TSC_REFUSER && v(g, 3, &tel, "GET", PC[i]) == TSC_REFUSER);
    }
    static const char *const OUI[][2] = {
        { "GET", "/" }, { "GET", "/display/DP-1" }, { "GET", "/api/status" }, { "GET", "/api/device" }, { "GET", "/api/control-state" },
        { "POST", "/api/offer" }, { "GET", "/api/sessions/ab/stats" }, { "POST", "/api/sessions/ab/audio" },
        { "POST", "/api/sessions/ab/stream" }, { "POST", "/api/sessions/ab/display" }, { "DELETE", "/api/sessions/ab" } };
    static const char *const NON[][2] = {
        { "GET", "/api/clipboard" }, { "POST", "/api/clipboard" }, { "GET", "/api/drop-target" }, { "POST", "/api/drop-target" },
        { "POST", "/api/files/upload" }, { "GET", "/api/files/download" }, { "POST", "/api/wake" }, { "POST", "/api/displays" },
        { "DELETE", "/api/displays/1" }, { "GET", "/api/displays/1/modes" }, { "POST", "/api/displays/1/mode" },
        { "POST", "/api/control-state" }, { "POST", "/api/unlock" }, { "POST", "/api/route-future" }, { "GET", "/api/route-future" },
        { "PUT", "/api/offer" }, { "POST", "/api/sessions/ab/autre" } };
    for (size_t i = 0; i < sizeof(OUI) / sizeof(OUI[0]); ++i) VERIFIE(v(g, 3, &tablette, OUI[i][0], OUI[i][1]) == TSC_LAISSER);
    for (size_t i = 0; i < sizeof(NON) / sizeof(NON[0]); ++i) {
        VERIFIE(v(g, 3, &tablette, NON[i][0], NON[i][1]) == TSC_REFUSER);
        VERIFIE(v(g, 3, &tel, NON[i][0], NON[i][1]) == TSC_LAISSER);
    }
    VERIFIE(tsc_garde_regarder_seulement(g, tablette.ip) && !tsc_garde_regarder_seulement(g, tel.ip));
    VERIFIE(tsc_garde_regarder_seulement(g, "100.64.0.99") && tsc_garde_regarder_seulement(g, "") && tsc_garde_regarder_seulement(g, NULL));
    VERIFIE(!tsc_garde_regarder_seulement(g, "127.0.0.1"));
    VERIFIE(tsc_garde_regler(g, "{\"appareils\":{}}", 16) && tsc_garde_regarder_seulement(g, tel.ip));     /* retiré en cours de session */
    VERIFIE(v(g, 4, &tel, "GET", "/api/status") == TSC_REFUSER);
    tsc_garde_detruire(g);
}

static void reseau_local(void) {
    tsc_appelant_t lan = { "192.168.1.20", "tel.exemple.ts.net", "nTEL", true };
    tsc_garde_t *g = neuve(REGLAGES);
    VERIFIE(v(g, 1, &lan, "GET", "/") == TSC_REFUSER && v(g, 1, &lan, "GET", "/app.js") == TSC_REFUSER);
    const char *r = "{\"appareils\":{\"tel\":{},\"lan-192-168-1-20\":{\"controle\":false}},\"reseau_local\":true}";
    VERIFIE(tsc_garde_regler(g, r, strlen(r)));
    tsc_decision_t d = tsc_garde_examiner(g, 1, &lan, "GET", "/");
    VERIFIE(d.verdict == TSC_ATTENDRE && !d.controle && strcmp(d.nom, "lan-192-168-1-20") == 0);   /* le nom annoncé ne compte pas */
    lan.ip = "192.168.1.21";
    VERIFIE(v(g, 1, &lan, "GET", "/") == TSC_REFUSER);
    tsc_garde_detruire(g);
}

static void sessions(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    accorder(g, 1, &tel);
    const char *ips[] = { tel.ip, tel.ip, "" };
    tsc_garde_tour(g, 2, ips, 3);
    VERIFIE(tsc_garde_nb_sessions(g) == 1 && strcmp(dernier, "session_ouverte") == 0);
    int n = nb_evenements;
    tsc_garde_tour(g, 3, ips, 1);
    VERIFIE(nb_evenements == n);
    char *j = tsc_garde_etat_json(g, 4);
    VERIFIE(j && strstr(j, "\"etat\":\"accorde\"") && strstr(j, "\"connecte\":true") && strstr(j, "\"sessions\":1"));
    tsc_liberer(j);
    tsc_garde_couper(g, 5, 1);
    VERIFIE(strcmp(dernier, "coupure") == 0 && v(g, 6, &tel, "GET", "/") == TSC_REFUSER);
    tsc_garde_tour(g, 7, NULL, 0);
    VERIFIE(tsc_garde_nb_sessions(g) == 0 && strcmp(dernier, "session_fermee") == 0);
    /* Beaucoup d'inconnus ne font oublier ni un refus, ni un accord. */
    for (int i = 0; i < 200; ++i) {
        char ip[32];
        snprintf(ip, sizeof(ip), "100.65.0.%d", i);
        tsc_appelant_t x = { ip, "x.exemple.ts.net", "nX", false };
        VERIFIE(v(g, 10 + (uint64_t)i, &x, "GET", "/") == TSC_REFUSER);
    }
    VERIFIE(v(g, 300, &tel, "GET", "/") == TSC_REFUSER && tsc_garde_etat(g, 300, tel.ip) == TSC_REFUSE);
    tsc_garde_detruire(g);
    char *l = tsc_ligne_journal("2026-12-22T01:00:00+0100", "accorde", "a\"b", NULL, "x\ny");
    VERIFIE(l && strstr(l, "a\\\"b") && !strchr(l, '\n') && !strstr(l, "\"ip\""));
    tsc_liberer(l);
}

/* Une durée choisie arrête la session ; la durée des réglages ne vaut que pour se connecter. */
static void accords_limites(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    const char *ips[] = { tel.ip };
    const uint64_t MIN = 60000;
    accorder(g, 1, &tel);
    tsc_garde_tour(g, 1, ips, 1);
    tsc_garde_tour(g, 241 * MIN, ips, 1);
    VERIFIE(tsc_garde_etat(g, 241 * MIN, tel.ip) == TSC_AUCUN && tsc_garde_session_permise(g, tel.ip));
    tsc_accord_t quart = { 15, false }, fou = { 1 << 30, false }, negatif = { -5, false };
    uint64_t t = 300 * MIN;
    VERIFIE(v(g, t, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_accorder(g, t, tel.ip, &quart, "test"));
    tsc_garde_tour(g, t + 14 * MIN, ips, 1);
    VERIFIE(tsc_garde_session_permise(g, tel.ip) && v(g, t + 14 * MIN, &tel, "GET", "/") == TSC_LAISSER);
    tsc_garde_tour(g, t + 15 * MIN, ips, 1);
    VERIFIE(!tsc_garde_session_permise(g, tel.ip));
    /* Redemander ne rouvre rien ; un nouvel accord, si. */
    VERIFIE(v(g, t + 16 * MIN, &tel, "GET", "/") == TSC_ATTENDRE && !tsc_garde_session_permise(g, tel.ip));
    VERIFIE(tsc_garde_repondre(g, t + 16 * MIN, tel.ip, true, "test") && tsc_garde_session_permise(g, tel.ip));
    tsc_garde_detruire(g);
    g = neuve(REGLAGES);
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_accorder(g, 1, tel.ip, &fou, "test"));
    VERIFIE(tsc_garde_etat(g, 7 * 24 * 60 * MIN, tel.ip) == TSC_ACCORDE && tsc_garde_etat(g, 7 * 24 * 60 * MIN + 1, tel.ip) == TSC_AUCUN);
    t = 8 * 24 * 60 * MIN;
    VERIFIE(v(g, t, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_accorder_nom(g, t, "TEL", &negatif, "test") == 1);
    VERIFIE(tsc_garde_etat(g, t + 239 * MIN, tel.ip) == TSC_ACCORDE);      /* absurde : la durée des réglages */
    tsc_garde_detruire(g);
}

static void regarder_cette_fois(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    tsc_accord_t voir = { 0, true };
    tsc_decision_t d = tsc_garde_examiner(g, 1, &tel, "GET", "/");
    VERIFIE(d.demander && d.controle && tsc_garde_accorder(g, 1, tel.ip, &voir, "test"));
    d = tsc_garde_examiner(g, 2, &tel, "GET", "/");
    VERIFIE(d.verdict == TSC_LAISSER && !d.controle && tsc_garde_regarder_seulement(g, tel.ip));
    VERIFIE(v(g, 2, &tel, "GET", "/api/clipboard") == TSC_REFUSER && v(g, 2, &tel, "POST", "/api/offer") == TSC_LAISSER);
    VERIFIE(v(g, 2, &tel, "POST", "/api/files/upload") == TSC_REFUSER && v(g, 2, &tel, "GET", "/api/drop-target") == TSC_REFUSER);
    /* L'autre adresse du même appareil n'en a pas plus. */
    VERIFIE(v(g, 3, &tel6, "GET", "/") == TSC_LAISSER && tsc_garde_regarder_seulement(g, tel6.ip));
    VERIFIE(v(g, 3, &tel6, "GET", "/api/clipboard") == TSC_REFUSER);
    /* L'accord expire, la session dure : elle ne gagne pas le contrôle, pas même pendant la demande suivante. */
    uint64_t t = 241 * 60000;
    VERIFIE(tsc_garde_etat(g, t, tel.ip) == TSC_AUCUN && tsc_garde_regarder_seulement(g, tel.ip));
    VERIFIE(v(g, t, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_regarder_seulement(g, tel.ip));
    VERIFIE(tsc_garde_repondre(g, t, tel.ip, true, "test") && !tsc_garde_regarder_seulement(g, tel.ip));
    /* Accepter « avec contrôle » n'élève jamais un appareil qui regarde seulement. */
    tsc_accord_t plein = { 60, false };
    VERIFIE(v(g, t, &tablette, "GET", "/") == TSC_ATTENDRE && tsc_garde_accorder(g, t, tablette.ip, &plein, "test"));
    VERIFIE(tsc_garde_regarder_seulement(g, tablette.ip) && v(g, t, &tablette, "GET", "/api/clipboard") == TSC_REFUSER);
    /* L'adresse passe à un autre appareil : ni l'accord ni sa restriction ne suivent. */
    tsc_garde_detruire(g);
    g = neuve(REGLAGES);
    tsc_appelant_t fixe = { "100.64.0.9", "fixe.exemple.ts.net", "nFIXE", false };
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_ATTENDRE && tsc_garde_accorder(g, 1, tel.ip, &voir, "test"));
    VERIFIE(v(g, 2, &fixe, "GET", "/") == TSC_ATTENDRE && tsc_garde_repondre(g, 2, fixe.ip, true, "test"));
    VERIFIE(!tsc_garde_regarder_seulement(g, fixe.ip));
    tsc_garde_detruire(g);
}

static void sessions_a_fermer(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    VERIFIE(tsc_garde_session_permise(g, "127.0.0.1") && !tsc_garde_session_permise(g, "100.64.0.99") && !tsc_garde_session_permise(g, NULL));
    accorder(g, 1, &tel);
    VERIFIE(tsc_garde_session_permise(g, tel.ip));
    VERIFIE(tsc_garde_repondre_nom(g, 2, "tel", false, "test") == 1 && !tsc_garde_session_permise(g, tel.ip));      /* refusé pendant la session */
    tsc_garde_detruire(g);
    g = neuve(REGLAGES);
    accorder(g, 1, &tel);
    const char *sans = "{\"appareils\":{\"tablette\":{}}}";
    VERIFIE(tsc_garde_regler(g, sans, strlen(sans)) && !tsc_garde_session_permise(g, tel.ip));      /* retiré de la liste */
    VERIFIE(tsc_garde_regler(g, REGLAGES, strlen(REGLAGES)) && tsc_garde_session_permise(g, tel.ip));
    tsc_garde_detruire(g);
    const char *lan = "{\"appareils\":{\"lan-192-0-2-7\":{}},\"reseau_local\":true,\"accord_sur_le_pc\":false}", *ferme = "{\"appareils\":{\"lan-192-0-2-7\":{}},\"accord_sur_le_pc\":false}";
    tsc_appelant_t voisin = { "192.0.2.7", "", "", true };
    g = neuve(lan);
    VERIFIE(v(g, 1, &voisin, "GET", "/") == TSC_LAISSER && tsc_garde_session_permise(g, voisin.ip));
    VERIFIE(tsc_garde_regler(g, ferme, strlen(ferme)) && !tsc_garde_session_permise(g, voisin.ip));
    tsc_garde_detruire(g);
}

static void demandes_numerotees(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    uint32_t une = tsc_garde_examiner(g, 1, &tel, "GET", "/").demande;
    VERIFIE(une && tsc_garde_demande_en_cours(g, 2, tel.ip, une) && tsc_garde_examiner(g, 2, &tel6, "GET", "/").demande == une);
    uint64_t t = 1 + TSC_ATTENTE_ACCORD_MS;
    VERIFIE(!tsc_garde_demande_en_cours(g, t, tel.ip, une));
    uint32_t deux = tsc_garde_examiner(g, t, &tel, "GET", "/").demande;
    VERIFIE(deux != une && tsc_garde_demande_en_cours(g, t, tel.ip, deux) && !tsc_garde_demande_en_cours(g, t, tel.ip, une));
    VERIFIE(tsc_garde_repondre(g, t, tel.ip, true, "test") && !tsc_garde_demande_en_cours(g, t, tel.ip, deux));
    tsc_garde_detruire(g);
}

/* Requête acceptée puis retenue : la session qu'elle ouvre après une coupure ou un refus n'a plus d'accord, même une fois le refus de
 * deux minutes passé. Elle ne donne ni l'image ni le contrôle. */
static void session_retenue(void) {
    const char *ips[] = { tel.ip };
    for (int cas = 0; cas < 3; ++cas) {
        tsc_garde_t *g = neuve(REGLAGES);
        accorder(g, 1, &tel);
        VERIFIE(!tsc_garde_regarder_seulement(g, tel.ip));
        tsc_garde_tour(g, 2, ips, 1);
        VERIFIE(tsc_garde_session_permise(g, tel.ip));
        uint64_t t = 1000;
        if (cas == 0) tsc_garde_couper(g, t, 1);
        if (cas == 1) VERIFIE(tsc_garde_repondre_nom(g, t, "tel", false, "test") == 1);
        if (cas == 2) t = 241 * 60000, tsc_garde_tour(g, t, ips, 1), tsc_garde_couper(g, t, 1);      /* accord déjà expiré */
        VERIFIE(!tsc_garde_session_permise(g, tel.ip) && tsc_garde_regarder_seulement(g, tel.ip));
        tsc_garde_tour(g, t + 1000, NULL, 0);
        t += TSC_DUREE_REFUS_MS + 5000;
        tsc_garde_tour(g, t, NULL, 0);
        VERIFIE(tsc_garde_regarder_seulement(g, tel.ip));              /* avant même le tour suivant */
        tsc_garde_tour(g, t + 1000, ips, 1);
        VERIFIE(!tsc_garde_session_permise(g, tel.ip) && tsc_garde_regarder_seulement(g, tel.ip));
        VERIFIE(v(g, t + 2000, &tel, "GET", "/") == TSC_ATTENDRE && !tsc_garde_session_permise(g, tel.ip));
        tsc_garde_detruire(g);
    }
    /* Une session bien ouverte survit à la fin des 4 h, contrôle compris ; sans accord demandé, rien ne change. */
    tsc_garde_t *g = neuve(REGLAGES);
    accorder(g, 1, &tel);
    tsc_garde_tour(g, 2, ips, 1);
    tsc_garde_tour(g, 300 * 60000, ips, 1);
    VERIFIE(tsc_garde_session_permise(g, tel.ip) && !tsc_garde_regarder_seulement(g, tel.ip));
    /* Le téléphone change de réseau : dix secondes d'absence ne la font pas perdre, une minute si. */
    uint64_t t4 = 300 * 60000;
    tsc_garde_tour(g, t4 + 1000, NULL, 0);
    tsc_garde_tour(g, t4 + 11000, ips, 1);
    VERIFIE(tsc_garde_session_permise(g, tel.ip) && !tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_tour(g, t4 + 12000, NULL, 0);
    tsc_garde_tour(g, t4 + 60000, NULL, 0);
    tsc_garde_tour(g, t4 + 61000, ips, 1);
    VERIFIE(!tsc_garde_session_permise(g, tel.ip) && tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_detruire(g);
    const char *libre = "{\"appareils\":{\"tel\":{}},\"accord_sur_le_pc\":false}";
    g = neuve(libre);
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER && !tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_tour(g, 2, ips, 1);
    VERIFIE(tsc_garde_session_permise(g, tel.ip));
    tsc_garde_detruire(g);
}

/* empreintes.json présent mais abîmé : personne n'est épinglé à neuf, le fichier n'est pas remplacé. */
static void empreintes_abimees(void) {
    tsc_garde_t *g = neuve(REGLAGES);
    tsc_garde_lire_empreintes(g, "{\"tel\":", 7);
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_REFUSER && tsc_garde_empreintes_a_ecrire(g) == NULL);
    tsc_appelant_t fixe = { "100.64.0.12", "fixe.exemple.ts.net", "nFIXE", false };
    VERIFIE(v(g, 1, &fixe, "GET", "/") == TSC_ATTENDRE);               /* identifiant écrit dans garde.json : pas besoin d'elles */
    tsc_garde_lire_empreintes(g, "{\"tel\":\"nTEL\"}", 14);
    VERIFIE(v(g, 2, &tel, "GET", "/") == TSC_ATTENDRE);
    tsc_garde_detruire(g);
}

/* Même quand le PC ne demande pas d'accord, refuser et couper tiennent deux minutes. */
static void couper_sans_accord(void) {
    const char *libre = "{\"appareils\":{\"tel\":{},\"tablette\":{}},\"accord_sur_le_pc\":false}", *ips[] = { tel.ip };
    for (int cas = 0; cas < 2; ++cas) {
        tsc_garde_t *g = neuve(libre);
        VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER);
        tsc_garde_tour(g, 2, ips, 1);
        if (cas) VERIFIE(tsc_garde_repondre_nom(g, 3, "tel", false, "test") == 1);
        else tsc_garde_couper(g, 3, 1);
        VERIFIE(v(g, 4, &tel, "GET", "/") == TSC_REFUSER && !tsc_garde_session_permise(g, tel.ip) && tsc_garde_regarder_seulement(g, tel.ip));
        VERIFIE(v(g, 4 + TSC_DUREE_REFUS_MS, &tel, "GET", "/") == TSC_LAISSER && !tsc_garde_regarder_seulement(g, tel.ip));
        tsc_garde_detruire(g);
    }
}

/* « lan-… » désigne une adresse du réseau local : un appareil du tailnet qui prend ce nom n'hérite pas de son entrée. */
static void nom_du_reseau_local(void) {
    const char *r = "{\"appareils\":{\"lan-192-0-2-7\":{},\"lan-bureau\":{\"id\":\"nBUR\"}},\"reseau_local\":true}";
    tsc_garde_t *g = neuve(r);
    tsc_appelant_t faux = { "100.64.0.20", "lan-192-0-2-7.exemple.ts.net", "nFAUX", false }, vrai = { "192.0.2.7", "", "", true };
    tsc_appelant_t bureau = { "100.64.0.21", "lan-bureau.exemple.ts.net", "nBUR", false };
    VERIFIE(v(g, 1, &faux, "GET", "/") == TSC_REFUSER && tsc_garde_empreintes_a_ecrire(g) == NULL);
    VERIFIE(v(g, 1, &vrai, "GET", "/") == TSC_ATTENDRE && v(g, 1, &bureau, "GET", "/") == TSC_ATTENDRE);
    tsc_garde_detruire(g);
}

/* « Toujours accepter » : un appareil entre sans accord, les autres non. */
static void toujours_accepter(void) {
    const char *r = "{\"appareils\":{\"tel\":{\"id\":\"nTEL\",\"sans_demander\":true},\"tablette\":{\"sans_demander\":true},"
                    "\"fixe\":{\"id\":\"nFIXE\",\"sans_demander\":\"true\"},\"lan-192-0-2-7\":{\"id\":\"nLAN\",\"sans_demander\":true}},\"reseau_local\":true}";
    const char *ips[] = { tel.ip };
    tsc_garde_t *g = neuve(r);
    tsc_decision_t d = tsc_garde_examiner(g, 1, &tel, "GET", "/");
    VERIFIE(d.verdict == TSC_LAISSER && !d.demander && d.controle && !tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_tour(g, 2, ips, 1);
    VERIFIE(tsc_garde_session_permise(g, tel.ip));
    /* Des jours plus tard, toujours sans demander. */
    VERIFIE(v(g, 9ULL * 86400000ULL, &tel, "GET", "/") == TSC_LAISSER && v(g, 9ULL * 86400000ULL, &tel6, "GET", "/") == TSC_LAISSER);
    /* Sans identifiant écrit, avec une valeur douteuse, ou par le réseau local : on demande. */
    tsc_appelant_t fixe = { "100.64.0.12", "fixe.exemple.ts.net", "nFIXE", false }, voisin = { "192.0.2.7", "", "", true };
    VERIFIE(v(g, 3, &tablette, "GET", "/") == TSC_ATTENDRE && v(g, 3, &fixe, "GET", "/") == TSC_ATTENDRE && v(g, 3, &voisin, "GET", "/") == TSC_ATTENDRE);
    /* Un autre appareil sous ce nom n'entre pas et n'a aucun droit. */
    tsc_appelant_t faux = { "100.64.0.66", "tel.exemple.ts.net", "nFAUX", false };
    VERIFIE(v(g, 4, &faux, "GET", "/") == TSC_REFUSER && tsc_garde_regarder_seulement(g, faux.ip) && !tsc_garde_session_permise(g, faux.ip));
    tsc_garde_detruire(g);
    /* Refuser et couper tiennent deux minutes ; ensuite il entre de nouveau. */
    for (int cas = 0; cas < 2; ++cas) {
        g = neuve(r);
        VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER);
        if (cas) VERIFIE(tsc_garde_repondre_nom(g, 3, "tel", false, "test") == 1);
        else tsc_garde_couper(g, 3, 0);
        VERIFIE(v(g, 4, &tel, "GET", "/") == TSC_REFUSER && v(g, 4, &tel6, "GET", "/") == TSC_REFUSER && tsc_garde_regarder_seulement(g, tel.ip) && !tsc_garde_session_permise(g, tel.ip));
        VERIFIE(v(g, 4 + TSC_DUREE_REFUS_MS, &tel, "GET", "/") == TSC_LAISSER);
        tsc_garde_detruire(g);
    }
    /* « Regarder seulement » dans la liste reste vrai. */
    g = neuve("{\"appareils\":{\"tel\":{\"id\":\"nTEL\",\"controle\":false,\"sans_demander\":true}}}");
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER && v(g, 1, &tel, "POST", "/api/clipboard") == TSC_REFUSER && tsc_garde_regarder_seulement(g, tel.ip));
    tsc_garde_detruire(g);
    /* Choisi pendant que la demande attend : elle est acceptée. Retiré ensuite : la session en cours reste, la suivante redemande. */
    g = neuve(REGLAGES);
    uint32_t n = tsc_garde_examiner(g, 1, &tel, "GET", "/").demande;
    VERIFIE(tsc_garde_regler(g, r, strlen(r)) && !tsc_garde_demande_en_cours(g, 2, tel.ip, n) && tsc_garde_etat(g, 2, tel.ip) == TSC_ACCORDE);
    tsc_garde_detruire(g);
    g = neuve(r);
    VERIFIE(v(g, 1, &tel, "GET", "/") == TSC_LAISSER);
    tsc_garde_tour(g, 2, ips, 1);
    VERIFIE(tsc_garde_regler(g, REGLAGES, strlen(REGLAGES)) && tsc_garde_session_permise(g, tel.ip) && v(g, 3, &tel, "GET", "/") == TSC_ATTENDRE);
    char *j = tsc_garde_etat_json(g, 3);
    VERIFIE(j && !strstr(j, "\"sans_demander\":true"));
    tsc_liberer(j);
    VERIFIE(tsc_garde_regler(g, r, strlen(r)));
    j = tsc_garde_etat_json(g, 4);
    VERIFIE(j && strstr(j, "\"nom\":\"tel\",\"controle\":true,\"sans_demander\":true") && strstr(j, "\"nom\":\"tablette\",\"controle\":true,\"sans_demander\":false"));
    tsc_liberer(j);
    tsc_garde_detruire(g);
}

int main(void) {
    toujours_accepter();
    session_retenue();
    couper_sans_accord();
    nom_du_reseau_local();
    empreintes_abimees();
    accords_limites();
    regarder_cette_fois();
    sessions_a_fermer();
    demandes_numerotees();
    fermee_par_defaut();
    reglages_douteux();
    identite();
    accord();
    deux_adresses();
    routes();
    reseau_local();
    sessions();
    if (echecs) { fprintf(stderr, "%d echec(s) sur %d\n", echecs, faits); return 1; }
    printf("test_tsc_garde : %d verifications, OK\n", faits);
    return 0;
}
