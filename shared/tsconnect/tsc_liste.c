/* TailscaleConnect : la liste des appareils et l'historique (voir tsc_liste.h). C11 seul, pour les trois systèmes. */
#include "tsc_liste.h"
#include "tsc_langue.h"

#include "tr_json.h"
#include "tsc_garde.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LISTE 32      /* comme la garde commune */

/* Comme strcasecmp, pour les lettres sans accent. */
static int comparer(const char *a, const char *b) {
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
}

/* ------------------------------------------------------------ écrire du JSON */

typedef struct { char *t; size_t n, cap; bool rate; } tampon_t;

static void ajouter(tampon_t *f, const char *s, size_t n) {
    if (f->rate) return;
    if (f->n + n + 1 > f->cap) {
        size_t cap = (f->n + n + 1) * 2;
        char *plus = realloc(f->t, cap);
        if (!plus) { f->rate = true; return; }
        f->t = plus;
        f->cap = cap;
    }
    memcpy(f->t + f->n, s, n);
    f->t[f->n += n] = '\0';
}
static void mots(tampon_t *f, const char *s) { ajouter(f, s, strlen(s)); }
static void lettre(tampon_t *f, char c) { ajouter(f, &c, 1); }
/* Courts morceaux seulement (nombres, vrai ou faux). */
static void format_(tampon_t *f, const char *modele, ...) {
    char b[128];
    va_list args;
    va_start(args, modele);
    int n = vsnprintf(b, sizeof(b), modele, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(b)) f->rate = true;
    else ajouter(f, b, (size_t)n);
}
static char *rendre(tampon_t *f) {
    if (!f->rate) return f->t;
    free(f->t);
    return NULL;
}

static void texte_json(tampon_t *f, const char *s, size_t n) {
    tr_jb_t jb;
    tr_jb_init(&jb, n + 16);
    tr_jb_strn(&jb, s, n);
    char *t = tr_jb_take(&jb, NULL);
    mots(f, t ? t : "\"\"");
    free(t);
}

static void marge(tampon_t *f, int n) { lettre(f, '\n'); for (int i = 0; i < n; ++i) mots(f, "  "); }

static void valeur_json(tampon_t *f, const tr_jv_t *v, int niveau) {
    if (!v) { mots(f, "null"); return; }
    switch (v->type) {
    case TR_JV_NULL: mots(f, "null"); break;
    case TR_JV_BOOL: mots(f, v->u.b ? "true" : "false"); break;
    case TR_JV_NUMBER:
        if (v->u.num.is_int) format_(f, "%lld", (long long)v->u.num.i);
        else format_(f, "%.17g", v->u.num.d);
        break;
    case TR_JV_STRING: texte_json(f, v->u.str.s, v->u.str.len); break;
    case TR_JV_ARRAY:
        lettre(f, '[');
        for (size_t i = 0; i < v->u.arr.count; ++i) {
            if (i) mots(f, ", ");
            valeur_json(f, v->u.arr.items[i], niveau + 1);
        }
        lettre(f, ']');
        break;
    case TR_JV_OBJECT:
        lettre(f, '{');
        for (size_t i = 0; i < v->u.obj.count; ++i) {
            if (i) lettre(f, ',');
            marge(f, niveau + 1);
            texte_json(f, v->u.obj.pairs[i].key, strlen(v->u.obj.pairs[i].key));
            mots(f, ": ");
            valeur_json(f, v->u.obj.pairs[i].val, niveau + 1);
        }
        if (v->u.obj.count) marge(f, niveau);
        lettre(f, '}');
        break;
    }
}

/* ------------------------------------------------------------------ la liste */

/* Un appareil compte s'il a un objet ou « true », comme dans la garde. */
static bool compte(const tr_jv_t *v) { return tr_jv_is_obj(v) || tr_jv_bool(v, false); }
static bool droit(const tr_jv_t *v) {
    const tr_jv_t *c = tr_jv_get(v, "controle");
    return c ? tr_jv_bool(c, false) : true;
}

/* Un identifiant est-il écrit pour cet appareil ? Sans lui, la garde ignore « sans_demander ». */
static bool a_un_id(const tr_jv_t *v) { return tr_jv_str(tr_jv_get(v, "id"), "")[0] != '\0'; }
static bool de_confiance(const tr_jv_t *v) { return a_un_id(v) && tr_jv_bool(tr_jv_get(v, "sans_demander"), false); }

typedef enum { DROITS, CONFIANCE, RETRAIT } action_t;

/* Réécrit garde.json. DROITS : ajoute `nom` ou change ce qu'il peut faire (oui : contrôle) ; CONFIANCE : lui demander l'accord ou non
 * (oui : ne plus demander), sans toucher au reste ; RETRAIT : l'enlève. */
static char *reecrire(const char *json, const char *nom, const char *id, bool oui, action_t action, tsc_liste_t *res) {
    const bool retirer = action == RETRAIT, confiance = action == CONFIANCE;
    tr_jv_t *r = tr_json_parse(json ? json : "", json ? strlen(json) : 0);
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    if (!tr_jv_is_obj(r) || (app && !tr_jv_is_obj(app))) {
        tr_json_free(r);
        *res = TSC_LISTE_ILLISIBLE;
        return NULL;
    }
    size_t deja = 0, total = 0;
    for (size_t i = 0; app && i < app->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        total += compte(p->val);
        if (comparer(p->key, nom) == 0 && (retirer || compte(p->val))) deja++;
    }
    *res = TSC_LISTE_FAITE;
    if ((retirer || confiance) && !deja) *res = TSC_LISTE_INCHANGEE;
    if (!retirer && !deja && total >= MAX_LISTE) *res = TSC_LISTE_PLEINE;
    if (*res != TSC_LISTE_FAITE) {
        tr_json_free(r);
        return NULL;
    }
    tampon_t sortie = { 0 }, *f = &sortie;
    lettre(f, '{');
    bool fait = false;
    size_t n = r->u.obj.count;
    for (size_t i = 0; i < n || !app; ++i) {
        bool liste = i < n ? strcmp(r->u.obj.pairs[i].key, "appareils") == 0 && r->u.obj.pairs[i].val == app : true;
        if (i) lettre(f, ',');
        marge(f, 1);
        if (!liste) {
            texte_json(f, r->u.obj.pairs[i].key, strlen(r->u.obj.pairs[i].key));
            mots(f, ": ");
            valeur_json(f, r->u.obj.pairs[i].val, 1);
            continue;
        }
        mots(f, "\"appareils\": {");
        bool premier = true;
        for (size_t j = 0; app && j < app->u.obj.count; ++j) {
            const tr_jv_pair_t *p = &app->u.obj.pairs[j];
            bool lui = comparer(p->key, nom) == 0;
            if (lui && (retirer || fait)) continue;
            if (!premier) lettre(f, ',');
            premier = false;
            marge(f, 2);
            texte_json(f, p->key, strlen(p->key));
            mots(f, ": ");
            if (!lui) { valeur_json(f, p->val, 2); continue; }
            /* Même appareil, autres droits : ses autres réglages restent ; un identifiant déjà écrit aussi. */
            fait = true;
            format_(f, "{ \"controle\": %s", (confiance ? droit(p->val) : oui) ? "true" : "false");
            /* Un identifiant vide ne compte pas ; il est remplacé par celui qu'on donne. */
            bool a_id = a_un_id(p->val), mettre_id = !a_id && (confiance ? oui : !compte(p->val)) && id && id[0];
            for (size_t k = 0; tr_jv_is_obj(p->val) && k < p->val->u.obj.count; ++k) {
                const tr_jv_pair_t *q = &p->val->u.obj.pairs[k];
                if (strcmp(q->key, "controle") == 0 || (confiance && strcmp(q->key, "sans_demander") == 0) || (mettre_id && strcmp(q->key, "id") == 0)) continue;
                mots(f, ", ");
                texte_json(f, q->key, strlen(q->key));
                mots(f, ": ");
                valeur_json(f, q->val, 3);
            }
            if (mettre_id) { mots(f, ", \"id\": "); texte_json(f, id, strlen(id)); }
            if (confiance && oui) mots(f, ", \"sans_demander\": true");
            mots(f, " }");
        }
        if (!retirer && !fait) {
            if (!premier) lettre(f, ',');
            premier = false;
            marge(f, 2);
            texte_json(f, nom, strlen(nom));
            format_(f, ": { \"controle\": %s", oui ? "true" : "false");
            if (id && id[0]) { mots(f, ", \"id\": "); texte_json(f, id, strlen(id)); }
            mots(f, " }");
            fait = true;
        }
        if (!premier) marge(f, 1);
        lettre(f, '}');
        if (!app) break;
    }
    mots(f, "\n}\n");
    tr_json_free(r);
    return rendre(f);
}

char *tsc_liste_autoriser(const char *json, const char *nom, const char *id, bool controle, tsc_liste_t *res) {
    return reecrire(json, nom, id, controle, DROITS, res);
}
char *tsc_liste_confiance(const char *json, const char *nom, const char *id, bool sans_demander, tsc_liste_t *res) {
    return reecrire(json, nom, id, sans_demander, CONFIANCE, res);
}
/* Le réglage « demander l'accord sur ce PC », pour tous. Le reste du fichier ne bouge pas. */
char *tsc_liste_accord(const char *json, bool demander) {
    tr_jv_t *r = tr_json_parse(json ? json : "", json ? strlen(json) : 0);
    if (!tr_jv_is_obj(r)) {
        tr_json_free(r);
        return NULL;
    }
    tampon_t sortie = { 0 }, *f = &sortie;
    lettre(f, '{');
    bool ecrit = false;
    for (size_t i = 0; i < r->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &r->u.obj.pairs[i];
        const bool lui = strcmp(p->key, "accord_sur_le_pc") == 0;
        if (lui && ecrit) continue;
        if (i) lettre(f, ',');
        marge(f, 1);
        texte_json(f, p->key, strlen(p->key));
        mots(f, ": ");
        if (lui) mots(f, demander ? "true" : "false"), ecrit = true;
        else valeur_json(f, p->val, 1);
    }
    if (!ecrit) format_(f, "%s\n  \"accord_sur_le_pc\": %s", r->u.obj.count ? "," : "", demander ? "true" : "false");
    mots(f, "\n}\n");
    tr_json_free(r);
    return rendre(f);
}
char *tsc_liste_retirer(const char *json, const char *nom, tsc_liste_t *res) { return reecrire(json, nom, NULL, false, RETRAIT, res); }

static void element(tr_jb_t *jb, const char *nom, const tsc_pair_t *p, const tr_jv_t *autorise, bool accord) {
    tr_jb_obj_begin(jb);
    tr_jb_kv_str(jb, "nom", nom);
    tr_jb_kv_str(jb, "os", p ? p->os : "");
    tr_jb_kv_str(jb, "ip", p ? p->ip : "");
    tr_jb_kv_bool(jb, "en_ligne", p && p->en_ligne);
    tr_jb_kv_bool(jb, "connu", p != NULL);
    tr_jb_kv_bool(jb, "autorise", autorise != NULL);
    tr_jb_kv_bool(jb, "controle", autorise && droit(autorise));
    tr_jb_kv_bool(jb, "sans_demander", autorise && (!accord || de_confiance(autorise)));      /* ce qui se passe vraiment */
    tr_jb_obj_end(jb);
}

char *tsc_liste_json(const char *reglages, const tsc_pair_t *pairs, size_t m) {
    tr_jv_t *r = reglages ? tr_json_parse(reglages, strlen(reglages)) : NULL;
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    const bool accord = tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true);
    size_t n = tr_jv_is_obj(app) ? app->u.obj.count : 0;
    tr_jb_t jb;
    tr_jb_init(&jb, 2048);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_arr_begin(&jb, "appareils");
    for (size_t i = 0; i < n; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        if (!compte(p->val)) continue;
        const tsc_pair_t *pair = NULL;
        for (size_t j = 0; j < m && !pair; ++j) {
            if (comparer(pairs[j].nom, p->key) == 0) pair = &pairs[j];
        }
        element(&jb, p->key, pair, p->val, accord);
    }
    for (size_t j = 0; j < m; ++j) {
        const char *nom = pairs[j].nom;
        bool deja = !nom[0];
        for (size_t i = 0; i < n && !deja; ++i) deja = compte(app->u.obj.pairs[i].val) && comparer(app->u.obj.pairs[i].key, nom) == 0;
        if (!deja) element(&jb, nom, &pairs[j], NULL, accord);
    }
    tr_jb_arr_end(&jb);
    tr_jb_obj_end(&jb);
    tr_json_free(r);
    return tr_jb_take(&jb, NULL);
}

/* -------------------------------------------------------------- l'historique */

typedef struct {
    char quand[40], appareil[64], ip[64], texte[160];
    const char *genre;      /* session, refus, alerte, liste */
    long long duree;        /* s ; -1 : sans objet ou inconnue ; -2 : en cours */
    int fois;
    long long debut;
} fait_t;

/* « 2026-12-24T21:00:00+0100 » en secondes ; 0 si ce n'en est pas une. */
static long long instant(const char *iso) {
    int a, mo, j, h, mi, s, dh, dm;
    char signe;
    if (sscanf(iso, "%4d-%2d-%2dT%2d:%2d:%2d%c%2d%2d", &a, &mo, &j, &h, &mi, &s, &signe, &dh, &dm) != 9) return 0;
    if (a < 1970 || mo < 1 || mo > 12 || j < 1 || j > 31 || (signe != '+' && signe != '-')) return 0;
    static const int AVANT[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    const int bis = mo > 2 && (a % 4 == 0 && (a % 100 != 0 || a % 400 == 0)), p = a - 1;
    const long long jours = 365LL * (a - 1970) + (p / 4 - p / 100 + p / 400) - (1969 / 4 - 1969 / 100 + 1969 / 400) + AVANT[mo - 1] + bis + j - 1;
    return jours * 86400 + h * 3600 + mi * 60 + s - (signe == '+' ? 1 : -1) * (dh * 3600LL + dm * 60);
}

static void phrase(fait_t *f, const char *genre, const char *format, const char *a, const char *b) {
    f->genre = genre;
    snprintf(f->texte, sizeof(f->texte), format, a, b);
}

char *tsc_historique_json(const char *journal, size_t max) {
    if (max == 0 || max > 200) max = 200;
    size_t cap = 0, n = 0;
    fait_t *faits = NULL;
    for (const char *l = journal ? journal : ""; *l;) {
        size_t long_ligne = strcspn(l, "\n");
        tr_jv_t *r = tr_json_parse(l, long_ligne);      /* une première ligne coupée est ignorée */
        l += long_ligne + (l[long_ligne] == '\n');
        const char *e = tr_jv_str(tr_jv_get(r, "evenement"), ""), *detail = tsc_journal_traduit(tr_jv_str(tr_jv_get(r, "detail"), ""));
        const char *ip = tr_jv_str(tr_jv_get(r, "ip"), ""), *quand = tr_jv_str(tr_jv_get(r, "quand"), "");
        const char *appareil = tsc_journal_traduit(tr_jv_str(tr_jv_get(r, "appareil"), "inconnu"));
        if (strcmp(e, "session_fermee") == 0) {
            for (size_t i = n; i-- > 0;) {
                if (faits[i].duree != -2 || strcmp(faits[i].ip, ip) != 0) continue;
                long long fin = instant(quand);
                faits[i].duree = fin && faits[i].debut && fin >= faits[i].debut ? fin - faits[i].debut : -1;
                break;
            }
        }
        /* Relancé sans avoir pu noter la fin des sessions : durée inconnue. */
        if (strcmp(e, "demarrage") == 0) for (size_t i = 0; i < n; ++i) if (faits[i].duree == -2) faits[i].duree = -1;
        fait_t f = { .duree = -1, .fois = 1 };
        snprintf(f.quand, sizeof(f.quand), "%s", quand);
        snprintf(f.appareil, sizeof(f.appareil), "%s", appareil);
        snprintf(f.ip, sizeof(f.ip), "%s", ip);
        if (strcmp(e, "session_ouverte") == 0) {
            phrase(&f, "session", tsc_t("connected%s%s", "connecté%s%s"), "", "");
            f.duree = -2;
            f.debut = instant(quand);
        } else if (strcmp(e, "refuse_inconnu") == 0) phrase(&f, "refus", tsc_t("refused: not on the list%s%s", "refusé : pas sur la liste%s%s"), "", "");
        else if (strcmp(e, "refuse") == 0) phrase(&f, "refus", tsc_t("refused on this computer%s%s", "refusé sur le PC%s%s"), "", "");
        else if (strcmp(e, "sans_reponse") == 0) phrase(&f, "refus", tsc_t("request left unanswered%s%s", "demande restée sans réponse%s%s"), "", "");
        else if (strcmp(e, "empreinte_differente") == 0) phrase(&f, "alerte", tsc_t("refused: not the device allowed under that name%s%s", "refusé : ce n'est pas l'appareil autorisé sous ce nom%s%s"), "", "");
        else if (strcmp(e, "coupure") == 0) phrase(&f, "alerte", tsc_t("everyone disconnected (%s)%s", "tout coupé (%s)%s"), detail, "");
        else if (strcmp(e, "session_arretee") == 0) phrase(&f, "alerte", tsc_t("session stopped: %s%s", "session arrêtée : %s%s"), detail, "");
        else if (strcmp(e, "appareil_autorise") == 0) phrase(&f, "liste", tsc_t("allowed%s%s", "autorisé%s%s"), detail[0] ? tsc_t(": ", " : ") : "", detail);
        else if (strcmp(e, "appareil_confiance") == 0) phrase(&f, "liste", "%s%s", detail, "");
        else if (strcmp(e, "appareil_retire") == 0) phrase(&f, "liste", tsc_t("removed from the list%s%s", "retiré de la liste%s%s"), "", "");
        tr_json_free(r);
        if (!f.genre) continue;
        /* Le même refus en boucle (un appareil hors liste qui interroge ce PC chaque minute) : une seule ligne par jour, comptée. */
        if (strcmp(f.genre, "refus") == 0) {
            size_t i = n;
            while (i-- > 0 && strncmp(faits[i].quand, f.quand, 10) == 0)
                if (strcmp(faits[i].appareil, f.appareil) == 0 && strcmp(faits[i].texte, f.texte) == 0) break;
            if (i < n && strncmp(faits[i].quand, f.quand, 10) == 0) {
                f.fois += faits[i].fois;
                memmove(&faits[i], &faits[i + 1], (n - i - 1) * sizeof(*faits));
                n--;
            }
        }
        if (n == cap) {
            fait_t *plus = realloc(faits, (cap = cap ? cap * 2 : 64) * sizeof(*faits));
            if (!plus) break;
            faits = plus;
        }
        faits[n++] = f;
    }
    tr_jb_t jb;
    tr_jb_init(&jb, 2048);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_arr_begin(&jb, "evenements");
    for (size_t i = n; i-- > 0 && n - i <= max;) {
        tr_jb_obj_begin(&jb);
        tr_jb_kv_str(&jb, "quand", faits[i].quand);
        tr_jb_kv_str(&jb, "genre", faits[i].genre);
        tr_jb_kv_str(&jb, "appareil", faits[i].appareil);
        tr_jb_kv_str(&jb, "texte", faits[i].texte);
        tr_jb_kv_bool(&jb, "en_cours", faits[i].duree == -2);
        if (faits[i].fois > 1) tr_jb_kv_int(&jb, "fois", faits[i].fois);
        if (faits[i].duree >= 0) tr_jb_kv_int(&jb, "duree_s", faits[i].duree);
        tr_jb_obj_end(&jb);
    }
    tr_jb_arr_end(&jb);
    tr_jb_obj_end(&jb);
    free(faits);
    return tr_jb_take(&jb, NULL);
}

/* -------------------------------------------------------- changer la liste */

void tsc_liste_liberer(char *texte) { free(texte); }

static void copier(char *out, size_t cap, const char *s, size_t n) {
    if (n >= cap) n = 0;
    if (n) memcpy(out, s, n);
    out[n] = '\0';
}

void tsc_pair_remplir(tsc_pair_t *p, const char *dns, const char *id, const char *os, const char *ip, bool en_ligne) {
    dns = dns ? dns : ""; id = id ? id : ""; os = os ? os : ""; ip = ip ? ip : "";
    copier(p->nom, sizeof(p->nom), dns, strcspn(dns, "."));
    copier(p->id, sizeof(p->id), id, strlen(id));
    copier(p->os, sizeof(p->os), os, strlen(os));
    copier(p->ip, sizeof(p->ip), ip, strlen(ip));
    p->en_ligne = en_ligne;
}

static bool nom_valide(const char *nom) {
    size_t n = nom ? strlen(nom) : 0;
    return n > 0 && n < 64 && strspn(nom, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == n && nom[0] != '-';
}
static bool du_reseau_local(const char *nom) {
    char debut[5] = "";
    for (int i = 0; i < 4 && nom[i]; ++i) debut[i] = nom[i];
    return comparer(debut, "lan-") == 0;
}

static const char *id_du_tailnet(const tsc_pair_t *pairs, size_t m, const char *nom) {
    const char *id = NULL;
    for (size_t j = 0; pairs && j < m; ++j) {
        if (comparer(pairs[j].nom, nom) != 0) continue;
        if (id && strcmp(id, pairs[j].id) != 0) return NULL;      /* deux appareils de ce nom : on ne choisit pas */
        id = pairs[j].id;
    }
    return id && id[0] ? id : NULL;
}

/* L'identifiant de `nom` : celui déjà épinglé, sinon celui du tailnet. */
static bool trouver_id(const char *empreintes, const tsc_pair_t *pairs, size_t m, const char *nom, char *id, size_t cap) {
    id[0] = '\0';
    if (empreintes) {
        tr_jv_t *r = tr_json_parse(empreintes, strlen(empreintes));
        const bool abimees = !tr_jv_is_obj(r);
        for (size_t i = 0; !abimees && i < r->u.obj.count; ++i) {
            if (comparer(r->u.obj.pairs[i].key, nom) != 0) continue;
            const char *s = tr_jv_str(r->u.obj.pairs[i].val, "");
            copier(id, cap, s, strlen(s));
        }
        tr_json_free(r);
        if (abimees) return false;
    }
    if (!id[0]) {
        const char *s = id_du_tailnet(pairs, m, nom);
        if (s) copier(id, cap, s, strlen(s));
    }
    return id[0] != '\0';
}

/* Ce PC ne demandait rien à personne et doit redemander à `nom` : l'accord redevient la règle, et les autres appareils de la liste
 * gardent leur entrée libre un par un. Celui dont l'identifiant est introuvable devra être accepté. */
static char *accord_un_par_un(const char *json, const tr_jv_t *app, const char *empreintes, const tsc_pair_t *pairs, size_t m, const char *nom) {
    char *texte = tsc_liste_accord(json, true);
    for (size_t i = 0; texte && i < app->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        char id[64] = "";
        if (!compte(p->val) || !nom_valide(p->key) || comparer(p->key, nom) == 0 || du_reseau_local(p->key)) continue;
        if (!a_un_id(p->val) && !trouver_id(empreintes, pairs, m, p->key, id, sizeof(id))) continue;
        tsc_liste_t res;
        char *plus = tsc_liste_confiance(texte, p->key, id, true, &res);
        if (plus) free(texte), texte = plus;
    }
    return texte;
}

char *tsc_liste_changer(const char *json, const char *empreintes, const tsc_pair_t *pairs, size_t m, const char *nom, const char *action,
                        tsc_changement_t *res) {
    const bool autoriser = strcmp(action, "autoriser") == 0, regarder = strcmp(action, "regarder") == 0, retirer = strcmp(action, "retirer") == 0;
    const bool toujours = strcmp(action, "toujours") == 0, demander = strcmp(action, "demander") == 0;
    *res = TSC_CHG_NOM;
    if (!nom_valide(nom) || !(autoriser || regarder || retirer || toujours || demander)) return NULL;
    if (toujours && du_reseau_local(nom)) { *res = TSC_CHG_RESEAU_LOCAL; return NULL; }
    if (!json) json = tsc_reglages_defaut();
    tr_jv_t *r = tr_json_parse(json, strlen(json));
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    if (!tr_jv_is_obj(r) || (app && !tr_jv_is_obj(app))) {
        tr_json_free(r);
        *res = TSC_CHG_ILLISIBLE;
        return NULL;
    }
    const tr_jv_t *lui = NULL;
    for (size_t i = 0; app && i < app->u.obj.count; ++i)
        if (comparer(app->u.obj.pairs[i].key, nom) == 0 && compte(app->u.obj.pairs[i].val)) lui = app->u.obj.pairs[i].val;
    char id[64] = "", *apres = NULL;
    tsc_liste_t l = TSC_LISTE_INCHANGEE;
    *res = TSC_CHG_FAIT;
    if (autoriser || regarder) {
        /* Un nouvel appareil doit exister sur le tailnet : son identifiant est retenu tout de suite, un autre qui prendrait son nom est
         * refusé. Les noms « lan-… » (réseau local) n'en ont pas. */
        const char *trouve = lui ? "" : id_du_tailnet(pairs, m, nom);
        if (!trouve && !du_reseau_local(nom)) *res = pairs ? TSC_CHG_PAS_SUR_LE_TAILNET : TSC_CHG_SANS_TAILSCALE;
        else apres = tsc_liste_autoriser(json, nom, trouve ? trouve : "", autoriser, &l);
    } else if (retirer) {
        apres = tsc_liste_retirer(json, nom, &l);
    } else if (!lui) {
        *res = TSC_CHG_PAS_SUR_LA_LISTE;
    } else if (toujours && !a_un_id(lui) && !trouver_id(empreintes, pairs, m, nom, id, sizeof(id))) {
        *res = TSC_CHG_SANS_ID;
    } else {
        const bool pour_tous = demander && !tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true);
        char *avant = pour_tous ? accord_un_par_un(json, app, empreintes, pairs, m, nom) : NULL;
        apres = tsc_liste_confiance(avant ? avant : json, nom, id, toujours, &l);
        free(avant);
    }
    tr_json_free(r);
    if (!apres && *res == TSC_CHG_FAIT) *res = l == TSC_LISTE_PLEINE ? TSC_CHG_PLEINE : l == TSC_LISTE_INCHANGEE ? TSC_CHG_PAS_SUR_LA_LISTE : TSC_CHG_ILLISIBLE;
    return apres;
}

void tsc_changement_message(tsc_changement_t res, const char *nom, const char *action, char *out, size_t cap) {
    const char *m = "";
    switch (res) {
    case TSC_CHG_FAIT:
        m = strcmp(action, "autoriser") == 0 ? tsc_t("%s: allowed.", "%s : autorisé.")
          : strcmp(action, "regarder") == 0 ? tsc_t("%s: allowed to watch only.", "%s : autorisé à regarder seulement.")
          : strcmp(action, "retirer") == 0 ? tsc_t("%s: removed, and its session closes if it has one.", "%s : retiré, sa session se ferme s'il en a une.")
          : strcmp(action, "toujours") == 0 ? tsc_t("%s: always accepted, this computer will not ask again.", "%s : toujours accepté, cet ordinateur ne demandera plus.")
          : tsc_t("%s: this computer will ask again.", "%s : cet ordinateur demandera de nouveau l'accord.");
        break;
    case TSC_CHG_NOM: m = tsc_t("Invalid device name or action.", "Nom d'appareil ou action refusés."); break;
    case TSC_CHG_ILLISIBLE: m = tsc_t("garde.json cannot be read: fix it first, nothing was changed.", "garde.json est illisible : corrige-le d'abord, rien n'a été changé."); break;
    case TSC_CHG_PLEINE: m = tsc_t("The list is full (32 devices).", "La liste est pleine (32 appareils)."); break;
    case TSC_CHG_PAS_SUR_LA_LISTE: m = tsc_t("“%s” is not on the list.", "« %s » n'est pas sur la liste."); break;
    case TSC_CHG_PAS_SUR_LE_TAILNET: m = tsc_t("“%s” is not a device of your tailnet.", "« %s » n'est pas un appareil de ton tailnet."); break;
    case TSC_CHG_SANS_TAILSCALE: m = tsc_t("Tailscale is not connected: “%s” cannot be checked.", "Tailscale n'est pas connecté : impossible de vérifier « %s »."); break;
    case TSC_CHG_RESEAU_LOCAL:
        m = tsc_t("Not for a local network device: only its address is known, and another device could take it.",
                  "Pas pour un appareil du réseau local : on n'y connaît que son adresse, un autre pourrait la prendre.");
        break;
    case TSC_CHG_SANS_ID:
        m = tsc_t("No Tailscale identifier found for “%s”: is Tailscale connected? Nothing was changed.",
                  "Identifiant Tailscale de « %s » introuvable : Tailscale est-il connecté ? Rien n'a été changé.");
        break;
    }
    const char *trou = strstr(m, "%s");
    if (!nom) nom = "";
    if (trou) snprintf(out, cap, "%.*s%s%s", (int)(trou - m), m, nom, trou + 2);
    else snprintf(out, cap, "%s", m);
}

const char *tsc_changement_evenement(const char *action, const char **detail) {
    *detail = strcmp(action, "autoriser") == 0 ? "contrôle" : strcmp(action, "regarder") == 0 ? "regarder seulement"
            : strcmp(action, "toujours") == 0 ? "entre sans demander" : strcmp(action, "demander") == 0 ? "l'accord est de nouveau demandé" : NULL;
    return strcmp(action, "retirer") == 0 ? "appareil_retire" : strcmp(action, "toujours") == 0 || strcmp(action, "demander") == 0 ? "appareil_confiance" : "appareil_autorise";
}
