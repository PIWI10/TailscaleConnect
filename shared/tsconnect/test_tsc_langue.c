/* La langue choisie, les noms de commandes, et les phrases dans les deux langues. */
#include "tsc_garde.h"
#include "tsc_langue.h"
#include "tsc_liste.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int nb_echecs;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ligne %d : %s\n", __LINE__, #c); nb_echecs++; } } while (0)

static const char *env[5][2];
static char *faux_getenv(const char *nom) {
    for (int i = 0; i < 5; ++i) if (env[i][0] && strcmp(env[i][0], nom) == 0) return (char *)env[i][1];
    return NULL;
}
static bool systeme_fr(const char *force, const char *lc_all, const char *lc_messages, const char *lang, const char *language) {
    const char *const n[5] = { "TSCONNECT_LANGUE", "LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE" };
    const char *const v[5] = { force, lc_all, lc_messages, lang, language };
    for (int i = 0; i < 5; ++i) env[i][0] = n[i], env[i][1] = v[i];
    return tsc_langue_est_fr(tsc_langue_du_systeme(faux_getenv));
}

static void choix(void) {
    VERIF(tsc_langue_est_fr("fr") && tsc_langue_est_fr("fr_FR.UTF-8") && tsc_langue_est_fr("fr-CA") && tsc_langue_est_fr("FR") && tsc_langue_est_fr("fr:en"));
    VERIF(!tsc_langue_est_fr("en") && !tsc_langue_est_fr("") && !tsc_langue_est_fr(NULL) && !tsc_langue_est_fr("f") && !tsc_langue_est_fr("fry") && !tsc_langue_est_fr("de_DE"));
    /* Rien de réglé, ou une langue qu'on n'a pas : anglais. */
    VERIF(!systeme_fr(NULL, NULL, NULL, NULL, NULL) && !systeme_fr(NULL, NULL, NULL, "de_DE.UTF-8", NULL) && !systeme_fr(NULL, NULL, NULL, "C.UTF-8", NULL));
    VERIF(systeme_fr(NULL, NULL, NULL, "fr_FR.UTF-8", NULL));
    /* LC_ALL, puis LC_MESSAGES, puis LANG ; vide compte comme absent. */
    VERIF(!systeme_fr(NULL, NULL, "en_US.UTF-8", "fr_FR.UTF-8", NULL) && systeme_fr(NULL, "", "", "fr_FR.UTF-8", ""));
    VERIF(systeme_fr(NULL, "fr_FR.UTF-8", "en_US.UTF-8", "en_US.UTF-8", NULL));
    /* LANGUAGE passe devant, sauf en locale C ; le premier de la liste compte. */
    VERIF(systeme_fr(NULL, NULL, NULL, "en_US.UTF-8", "fr:en") && !systeme_fr(NULL, NULL, NULL, "fr_FR.UTF-8", "en:fr"));
    VERIF(!systeme_fr(NULL, "C", NULL, "fr_FR.UTF-8", "fr") && !systeme_fr(NULL, NULL, NULL, NULL, "fr"));
    /* Le widget d'Omarchy impose la sienne. */
    VERIF(systeme_fr("fr", "C", NULL, "en_US.UTF-8", "en") && !systeme_fr("en", NULL, NULL, "fr_FR.UTF-8", "fr"));
    VERIF(!tsc_langue_fr() && strcmp(tsc_t("a", "b"), "a") == 0 && strcmp(tsc_langue_code(), "en") == 0);      /* l'anglais par défaut */
    tsc_langue_choisir("fr");
    VERIF(tsc_langue_fr() && strcmp(tsc_t("a", "b"), "b") == 0 && strcmp(tsc_langue_code(), "fr") == 0);
    tsc_langue_choisir("ja");
    VERIF(!tsc_langue_fr());
}

static void commandes(void) {
    static const char *const FR[] = { "garde", "accepter", "refuser", "couper", "liste", "autoriser", "retirer", "toujours", "demander", "historique",
                                      "lien", "appareils", "regarder" };
    /* Commandes de TailRemote : aucun nom anglais ne doit les cacher. */
    static const char *const AUTRES[] = { "up", "panel", "status", "start", "stop", "url", "update", "direct", "display", "wake", "help", "--help", "--version" };
    for (size_t i = 0; i < sizeof(FR) / sizeof(FR[0]); ++i) {
        VERIF(strcmp(tsc_commande(FR[i]), FR[i]) == 0);
        tsc_langue_choisir("fr");
        VERIF(strcmp(tsc_commande_montree(FR[i]), FR[i]) == 0);
        tsc_langue_choisir("en");
        VERIF(strcmp(tsc_commande_montree(FR[i]), FR[i]) != 0 && strcmp(tsc_commande(tsc_commande_montree(FR[i])), FR[i]) == 0);
    }
    for (size_t i = 0; i < sizeof(AUTRES) / sizeof(AUTRES[0]); ++i) VERIF(strcmp(tsc_commande(AUTRES[i]), AUTRES[i]) == 0);
    VERIF(strcmp(tsc_option("--minutes"), "--duree") == 0 && strcmp(tsc_option("--watch"), "--regarder") == 0 && strcmp(tsc_option("--always"), "--toujours") == 0);
    VERIF(strcmp(tsc_option("--json"), "--json") == 0 && strcmp(tsc_option("watch"), "watch") == 0);      /* un appareil peut s'appeler « watch » */
    VERIF(tsc_commande(NULL) == NULL && tsc_option(NULL) == NULL);
}

static bool refus(const char *attendu) {
    tsc_garde_t *g = tsc_garde_creer();
    const tsc_appelant_t nas = { "100.64.0.2", "nas.exemple.ts.net", "nNAS", false };
    const tsc_decision_t d = tsc_garde_examiner(g, 1000, &nas, "GET", "/");
    const bool ok = d.verdict == TSC_REFUSER && d.message && strcmp(d.message, attendu) == 0;
    tsc_garde_detruire(g);
    return ok;
}
static bool phrase(tsc_changement_t r, const char *action, const char *attendu) {
    char m[256];
    tsc_changement_message(r, "nas", action, m, sizeof(m));
    return strcmp(m, attendu) == 0;
}
/* Le journal reste écrit en français, quelle que soit la langue ; c'est l'historique qui se traduit. */
static bool historique(const char *attendu) {
    const char *detail;
    const char *evenement = tsc_changement_evenement("regarder", &detail);
    char *l1 = tsc_ligne_journal("2026-12-24T10:00:00+0100", evenement, "nas", NULL, detail);
    char *l2 = tsc_ligne_journal("2026-12-24T10:01:00+0100", "coupure", "ce PC", NULL, "2 session(s)");
    char journal[512];
    snprintf(journal, sizeof(journal), "%s\n%s\n", l1, l2);
    char *h = tsc_historique_json(journal, 5);
    const bool ok = strstr(l1, "regarder seulement") && strstr(l2, "ce PC") && h && strstr(h, attendu);
    tsc_liberer(l1);
    tsc_liberer(l2);
    tsc_liste_liberer(h);
    return ok;
}

static void phrases(void) {
    tsc_langue_choisir("en");
    VERIF(refus("This device is not allowed to connect to this computer."));
    VERIF(phrase(TSC_CHG_PAS_SUR_LA_LISTE, "retirer", "“nas” is not on the list.") && phrase(TSC_CHG_FAIT, "regarder", "nas: allowed to watch only."));
    VERIF(historique("\"texte\":\"allowed: watch only\"") && historique("\"appareil\":\"this computer\",\"texte\":\"everyone disconnected (2 session(s))\""));
    VERIF(strcmp(tsc_journal_traduit("my-phone"), "my-phone") == 0 && strcmp(tsc_journal_traduit("réseau local fermé"), "local network closed") == 0);
    tsc_langue_choisir("fr_FR.UTF-8");
    VERIF(refus("Cet appareil n'est pas autorisé à se connecter à ce PC."));
    VERIF(phrase(TSC_CHG_PAS_SUR_LA_LISTE, "retirer", "« nas » n'est pas sur la liste.") && phrase(TSC_CHG_FAIT, "regarder", "nas : autorisé à regarder seulement."));
    VERIF(historique("\"texte\":\"autorisé : regarder seulement\"") && historique("\"appareil\":\"ce PC\",\"texte\":\"tout coupé (2 session(s))\""));
    VERIF(strcmp(tsc_journal_traduit("réseau local fermé"), "réseau local fermé") == 0);
    /* Aucun message vide, dans aucune langue, et jamais le même dans les deux. */
    for (int r = TSC_CHG_FAIT; r <= TSC_CHG_SANS_ID; ++r) {
        char en[256], fr[256];
        tsc_langue_choisir("en");
        tsc_changement_message((tsc_changement_t)r, "nas", "retirer", en, sizeof(en));
        tsc_langue_choisir("fr");
        tsc_changement_message((tsc_changement_t)r, "nas", "retirer", fr, sizeof(fr));
        VERIF(en[0] && fr[0] && strcmp(en, fr) != 0);
    }
}

static void etats_et_dates(void) {
    static const char *const FAUX[] = { "", "hier", "2026-12-24", "2026-13-24T21:04", "2026-12-00T21:04", "2026-12-24 21:04", "2026-1a-24T21:04" };
    char d[32], court[4];
    tsc_langue_choisir("en");
    VERIF(strcmp(tsc_etat_montre("en_attente"), "waiting for your answer") == 0 && strcmp(tsc_etat_montre("autre"), "autre") == 0 && tsc_etat_montre(NULL)[0] == '\0');
    VERIF(strcmp(tsc_date_montree("2026-12-24T21:04:00+0100", d, sizeof(d)), "Dec 24 21:04") == 0);
    VERIF(strcmp(tsc_date_montree("2026-01-05T09:12", d, sizeof(d)), "Jan 5 09:12") == 0);
    for (size_t i = 0; i < sizeof(FAUX) / sizeof(FAUX[0]); ++i) VERIF(tsc_date_montree(FAUX[i], d, sizeof(d))[0] == '\0');
    VERIF(tsc_date_montree(NULL, d, sizeof(d))[0] == '\0' && strlen(tsc_date_montree("2026-12-24T21:04", court, sizeof(court))) == 3);
    tsc_langue_choisir("fr");
    VERIF(strcmp(tsc_etat_montre("en_attente"), "attend ta réponse") == 0 && strcmp(tsc_date_montree("2026-12-24T21:04", d, sizeof(d)), "24/12 21:04") == 0);
}

int main(void) {
    choix();
    commandes();
    phrases();
    etats_et_dates();
    if (nb_echecs) fprintf(stderr, "%d échec(s)\n", nb_echecs);
    else puts("tsc_langue : tout passe");
    return nb_echecs != 0;
}
