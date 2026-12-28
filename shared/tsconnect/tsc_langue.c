#include "tsc_langue.h"

#include <stdio.h>
#include <string.h>

/* Choisie au démarrage, avant tout autre fil. Un entier : jamais lu à moitié écrit. */
static volatile int francais;

bool tsc_langue_est_fr(const char *c) {
    if (!c || (c[0] != 'f' && c[0] != 'F') || (c[1] != 'r' && c[1] != 'R')) return false;
    return c[2] == '\0' || c[2] == '_' || c[2] == '-' || c[2] == '.' || c[2] == '@' || c[2] == ':';      /* « fry », le frison, n'en est pas */
}

void tsc_langue_choisir(const char *code) { francais = tsc_langue_est_fr(code); }
bool tsc_langue_fr(void) { return francais != 0; }
const char *tsc_langue_code(void) { return francais ? "fr" : "en"; }
const char *tsc_t(const char *en, const char *fr) { return francais ? fr : en; }

const char *tsc_langue_du_systeme(char *(*lire)(const char *)) {
    static const char *const LOCALES[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    const char *force = lire("TSCONNECT_LANGUE"), *locale = NULL;
    if (force && force[0]) return force;
    for (size_t i = 0; i < sizeof(LOCALES) / sizeof(LOCALES[0]) && !(locale && locale[0]); ++i) locale = lire(LOCALES[i]);
    if (!locale || !locale[0]) return "";
    if (strcmp(locale, "POSIX") == 0 || strcmp(locale, "C") == 0 || strncmp(locale, "C.", 2) == 0) return locale;
    const char *preferees = lire("LANGUAGE");
    return preferees && preferees[0] ? preferees : locale;
}

typedef struct { const char *en, *fr; } mot_t;

static const mot_t COMMANDES[] = {
    { "guard", "garde" },       { "accept", "accepter" },    { "refuse", "refuser" },        { "disconnect", "couper" },
    { "devices", "liste" },     { "allow", "autoriser" },    { "remove", "retirer" },        { "always", "toujours" },
    { "ask", "demander" },      { "history", "historique" }, { "link", "lien" },             { "computers", "appareils" },
    { "watch", "regarder" },
};
static const mot_t OPTIONS[] = { { "--minutes", "--duree" }, { "--watch", "--regarder" }, { "--always", "--toujours" } };

/* La garde écrit le journal en français depuis la première version : ces mots-là sont son format, pas des textes à montrer. */
static const mot_t JOURNAL[] = {
    { "this computer", "ce PC" },
    { "this Mac", "ce Mac" },
    { "unknown", "inconnu" },
    { "control", "contrôle" },
    { "watch only", "regarder seulement" },
    { "gets in without asking", "entre sans demander" },
    { "must be accepted again", "l'accord est de nouveau demandé" },
    { "no longer on the list", "plus sur la liste" },
    { "refused on this computer", "refusé sur le PC" },
    { "time is up", "durée écoulée" },
    { "local network closed", "réseau local fermé" },
};
#define NB(t) (sizeof(t) / sizeof((t)[0]))

static const char *en_francais(const mot_t *t, size_t n, const char *mot) {
    for (size_t i = 0; mot && i < n; ++i) if (strcmp(t[i].en, mot) == 0) return t[i].fr;
    return mot;
}
static const char *montrer(const mot_t *t, size_t n, const char *fr) {
    for (size_t i = 0; fr && i < n; ++i) if (strcmp(t[i].fr, fr) == 0) return tsc_t(t[i].en, t[i].fr);
    return fr;
}

const char *tsc_commande(const char *mot) { return en_francais(COMMANDES, NB(COMMANDES), mot); }
const char *tsc_option(const char *mot) { return en_francais(OPTIONS, NB(OPTIONS), mot); }
const char *tsc_commande_montree(const char *fr) { return montrer(COMMANDES, NB(COMMANDES), fr); }
const char *tsc_journal_traduit(const char *texte) { return montrer(JOURNAL, NB(JOURNAL), texte); }

const char *tsc_etat_montre(const char *etat) {
    if (!etat) return "";
    if (strcmp(etat, "en_attente") == 0) return tsc_t("waiting for your answer", "attend ta réponse");
    if (strcmp(etat, "accorde") == 0) return tsc_t("accepted", "accepté");
    if (strcmp(etat, "refuse") == 0) return tsc_t("refused", "refusé");
    if (strcmp(etat, "aucun") == 0) return tsc_t("no request", "aucune demande");
    return etat;
}

const char *tsc_date_montree(const char *quand, char *out, size_t cap) {
    static const char *const MOIS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (!out || cap == 0) return "";
    out[0] = '\0';
    static const char FORME[] = "0000-00-00T00:00";
    for (size_t i = 0; i < sizeof(FORME) - 1; ++i)
        if (!quand || (FORME[i] == '0' ? quand[i] < '0' || quand[i] > '9' : quand[i] != FORME[i])) return out;
    const int mois = (quand[5] - '0') * 10 + quand[6] - '0', jour = (quand[8] - '0') * 10 + quand[9] - '0';
    if (mois < 1 || mois > 12 || jour < 1 || jour > 31) return out;
    if (francais) snprintf(out, cap, "%02d/%02d %.5s", jour, mois, quand + 11);
    else snprintf(out, cap, "%s %d %.5s", MOIS[mois - 1], jour, quand + 11);
    return out;
}
