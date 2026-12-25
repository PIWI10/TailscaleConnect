#include "tsconnect_reglages.h"

#include "tr_json.h"
#include "tsc_garde.h"
#include "tsconnect_fichiers.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define MAX_LISTE 32      /* comme la garde commune */

/* ------------------------------------------------------------ écrire du JSON */

static void texte_json(FILE *f, const char *s, size_t n) {
    tr_jb_t jb;
    tr_jb_init(&jb, n + 16);
    tr_jb_strn(&jb, s, n);
    char *t = tr_jb_take(&jb, NULL);
    fputs(t ? t : "\"\"", f);
    free(t);
}

static void marge(FILE *f, int n) { fputc('\n', f); for (int i = 0; i < n; ++i) fputs("  ", f); }

static void valeur_json(FILE *f, const tr_jv_t *v, int niveau) {
    if (!v) { fputs("null", f); return; }
    switch (v->type) {
    case TR_JV_NULL: fputs("null", f); break;
    case TR_JV_BOOL: fputs(v->u.b ? "true" : "false", f); break;
    case TR_JV_NUMBER:
        if (v->u.num.is_int) fprintf(f, "%lld", (long long)v->u.num.i);
        else fprintf(f, "%.17g", v->u.num.d);
        break;
    case TR_JV_STRING: texte_json(f, v->u.str.s, v->u.str.len); break;
    case TR_JV_ARRAY:
        fputc('[', f);
        for (size_t i = 0; i < v->u.arr.count; ++i) {
            if (i) fputs(", ", f);
            valeur_json(f, v->u.arr.items[i], niveau + 1);
        }
        fputc(']', f);
        break;
    case TR_JV_OBJECT:
        fputc('{', f);
        for (size_t i = 0; i < v->u.obj.count; ++i) {
            if (i) fputc(',', f);
            marge(f, niveau + 1);
            texte_json(f, v->u.obj.pairs[i].key, strlen(v->u.obj.pairs[i].key));
            fputs(": ", f);
            valeur_json(f, v->u.obj.pairs[i].val, niveau + 1);
        }
        if (v->u.obj.count) marge(f, niveau);
        fputc('}', f);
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
        if (strcasecmp(p->key, nom) == 0 && (retirer || compte(p->val))) deja++;
    }
    *res = TSC_LISTE_FAITE;
    if ((retirer || confiance) && !deja) *res = TSC_LISTE_INCHANGEE;
    if (!retirer && !deja && total >= MAX_LISTE) *res = TSC_LISTE_PLEINE;
    char *out = NULL;
    size_t taille = 0;
    FILE *f = *res == TSC_LISTE_FAITE ? open_memstream(&out, &taille) : NULL;
    if (!f) {
        tr_json_free(r);
        return NULL;
    }
    fputc('{', f);
    bool fait = false;
    size_t n = r->u.obj.count;
    for (size_t i = 0; i < n || !app; ++i) {
        bool liste = i < n ? strcmp(r->u.obj.pairs[i].key, "appareils") == 0 && r->u.obj.pairs[i].val == app : true;
        if (i) fputc(',', f);
        marge(f, 1);
        if (!liste) {
            texte_json(f, r->u.obj.pairs[i].key, strlen(r->u.obj.pairs[i].key));
            fputs(": ", f);
            valeur_json(f, r->u.obj.pairs[i].val, 1);
            continue;
        }
        fputs("\"appareils\": {", f);
        bool premier = true;
        for (size_t j = 0; app && j < app->u.obj.count; ++j) {
            const tr_jv_pair_t *p = &app->u.obj.pairs[j];
            bool lui = strcasecmp(p->key, nom) == 0;
            if (lui && (retirer || fait)) continue;
            if (!premier) fputc(',', f);
            premier = false;
            marge(f, 2);
            texte_json(f, p->key, strlen(p->key));
            fputs(": ", f);
            if (!lui) { valeur_json(f, p->val, 2); continue; }
            /* Même appareil, autres droits : ses autres réglages restent ; un identifiant déjà écrit aussi. */
            fait = true;
            fprintf(f, "{ \"controle\": %s", (confiance ? droit(p->val) : oui) ? "true" : "false");
            /* Un identifiant vide ne compte pas ; il est remplacé par celui qu'on donne. */
            bool a_id = a_un_id(p->val), mettre_id = !a_id && (confiance ? oui : !compte(p->val)) && id && id[0];
            for (size_t k = 0; tr_jv_is_obj(p->val) && k < p->val->u.obj.count; ++k) {
                const tr_jv_pair_t *q = &p->val->u.obj.pairs[k];
                if (strcmp(q->key, "controle") == 0 || (confiance && strcmp(q->key, "sans_demander") == 0) || (mettre_id && strcmp(q->key, "id") == 0)) continue;
                fputs(", ", f);
                texte_json(f, q->key, strlen(q->key));
                fputs(": ", f);
                valeur_json(f, q->val, 3);
            }
            if (mettre_id) { fputs(", \"id\": ", f); texte_json(f, id, strlen(id)); }
            if (confiance && oui) fputs(", \"sans_demander\": true", f);
            fputs(" }", f);
        }
        if (!retirer && !fait) {
            if (!premier) fputc(',', f);
            premier = false;
            marge(f, 2);
            texte_json(f, nom, strlen(nom));
            fprintf(f, ": { \"controle\": %s", oui ? "true" : "false");
            if (id && id[0]) { fputs(", \"id\": ", f); texte_json(f, id, strlen(id)); }
            fputs(" }", f);
            fait = true;
        }
        if (!premier) marge(f, 1);
        fputc('}', f);
        if (!app) break;
    }
    fputs("\n}\n", f);
    bool ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    tr_json_free(r);
    if (!ok) { free(out); return NULL; }
    return out;
}

char *tsconnect_reglages_autoriser(const char *json, const char *nom, const char *id, bool controle, tsc_liste_t *res) {
    return reecrire(json, nom, id, controle, DROITS, res);
}
char *tsconnect_reglages_confiance(const char *json, const char *nom, const char *id, bool sans_demander, tsc_liste_t *res) {
    return reecrire(json, nom, id, sans_demander, CONFIANCE, res);
}
/* Le réglage « demander l'accord sur ce PC », pour tous. Le reste du fichier ne bouge pas. */
char *tsconnect_reglages_accord(const char *json, bool demander) {
    tr_jv_t *r = tr_json_parse(json ? json : "", json ? strlen(json) : 0);
    char *out = NULL;
    size_t taille = 0;
    FILE *f = tr_jv_is_obj(r) ? open_memstream(&out, &taille) : NULL;
    if (!f) {
        tr_json_free(r);
        return NULL;
    }
    fputc('{', f);
    bool ecrit = false;
    for (size_t i = 0; i < r->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &r->u.obj.pairs[i];
        const bool lui = strcmp(p->key, "accord_sur_le_pc") == 0;
        if (lui && ecrit) continue;
        if (i) fputc(',', f);
        marge(f, 1);
        texte_json(f, p->key, strlen(p->key));
        fputs(": ", f);
        if (lui) fputs(demander ? "true" : "false", f), ecrit = true;
        else valeur_json(f, p->val, 1);
    }
    if (!ecrit) fprintf(f, "%s\n  \"accord_sur_le_pc\": %s", r->u.obj.count ? "," : "", demander ? "true" : "false");
    fputs("\n}\n", f);
    bool ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    tr_json_free(r);
    if (!ok) { free(out); return NULL; }
    return out;
}
char *tsconnect_reglages_retirer(const char *json, const char *nom, tsc_liste_t *res) { return reecrire(json, nom, NULL, false, RETRAIT, res); }

/* Première étiquette du nom MagicDNS : le nom que compare la garde. */
static void nom_court(const tr_ts_peer_t *p, char *out, size_t cap) {
    size_t n = strcspn(p->dns, ".");
    if (n >= cap) n = 0;
    memcpy(out, p->dns, n);
    out[n] = '\0';
}

static void element(tr_jb_t *jb, const char *nom, const tr_ts_peer_t *p, const tr_jv_t *autorise, bool accord) {
    tr_jb_obj_begin(jb);
    tr_jb_kv_str(jb, "nom", nom);
    tr_jb_kv_str(jb, "os", p ? p->os : "");
    tr_jb_kv_str(jb, "ip", p ? p->ipv4 : "");
    tr_jb_kv_bool(jb, "en_ligne", p && p->online);
    tr_jb_kv_bool(jb, "connu", p != NULL);
    tr_jb_kv_bool(jb, "autorise", autorise != NULL);
    tr_jb_kv_bool(jb, "controle", autorise && droit(autorise));
    tr_jb_kv_bool(jb, "sans_demander", autorise && (!accord || de_confiance(autorise)));      /* ce qui se passe vraiment */
    tr_jb_obj_end(jb);
}

char *tsconnect_liste_json(const char *reglages, const tr_ts_status_t *st) {
    tr_jv_t *r = reglages ? tr_json_parse(reglages, strlen(reglages)) : NULL;
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    const bool accord = tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true);
    size_t n = tr_jv_is_obj(app) ? app->u.obj.count : 0, m = st ? st->peer_count : 0;
    if (m > TR_TS_MAX_PEERS) m = TR_TS_MAX_PEERS;
    tr_jb_t jb;
    tr_jb_init(&jb, 2048);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_arr_begin(&jb, "appareils");
    char nom[128];
    for (size_t i = 0; i < n; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        if (!compte(p->val)) continue;
        const tr_ts_peer_t *pair = NULL;
        for (size_t j = 0; j < m && !pair; ++j) {
            nom_court(&st->peers[j], nom, sizeof(nom));
            if (strcasecmp(nom, p->key) == 0) pair = &st->peers[j];
        }
        element(&jb, p->key, pair, p->val, accord);
    }
    for (size_t j = 0; j < m; ++j) {
        nom_court(&st->peers[j], nom, sizeof(nom));
        bool deja = !nom[0];
        for (size_t i = 0; i < n && !deja; ++i) deja = compte(app->u.obj.pairs[i].val) && strcasecmp(app->u.obj.pairs[i].key, nom) == 0;
        if (!deja) element(&jb, nom, &st->peers[j], NULL, accord);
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
    time_t debut;
} fait_t;

static time_t instant(const char *iso) {      /* 2026-12-24T21:00:00+0100 */
    struct tm t = { 0 };
    const char *fin = strptime(iso, "%Y-%m-%dT%H:%M:%S%z", &t);
    if (!fin) return 0;
    long decalage = t.tm_gmtoff;
    return timegm(&t) - decalage;
}

static void phrase(fait_t *f, const char *genre, const char *format, const char *a, const char *b) {
    f->genre = genre;
    snprintf(f->texte, sizeof(f->texte), format, a, b);
}

char *tsconnect_historique_json(const char *journal, size_t max) {
    if (max == 0 || max > 200) max = 200;
    size_t cap = 0, n = 0;
    fait_t *faits = NULL;
    for (const char *l = journal ? journal : ""; *l;) {
        size_t long_ligne = strcspn(l, "\n");
        tr_jv_t *r = tr_json_parse(l, long_ligne);      /* une première ligne coupée est ignorée */
        l += long_ligne + (l[long_ligne] == '\n');
        const char *e = tr_jv_str(tr_jv_get(r, "evenement"), ""), *detail = tr_jv_str(tr_jv_get(r, "detail"), "");
        const char *ip = tr_jv_str(tr_jv_get(r, "ip"), ""), *quand = tr_jv_str(tr_jv_get(r, "quand"), "");
        const char *appareil = tr_jv_str(tr_jv_get(r, "appareil"), "inconnu");
        if (strcmp(e, "session_fermee") == 0) {
            for (size_t i = n; i-- > 0;) {
                if (faits[i].duree != -2 || strcmp(faits[i].ip, ip) != 0) continue;
                time_t fin = instant(quand);
                faits[i].duree = fin && faits[i].debut && fin >= faits[i].debut ? (long long)(fin - faits[i].debut) : -1;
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
            phrase(&f, "session", "connecté%s%s", "", "");
            f.duree = -2;
            f.debut = instant(quand);
        } else if (strcmp(e, "refuse_inconnu") == 0) phrase(&f, "refus", "refusé : pas sur la liste%s%s", "", "");
        else if (strcmp(e, "refuse") == 0) phrase(&f, "refus", "refusé sur le PC%s%s", "", "");
        else if (strcmp(e, "sans_reponse") == 0) phrase(&f, "refus", "demande restée sans réponse%s%s", "", "");
        else if (strcmp(e, "empreinte_differente") == 0) phrase(&f, "alerte", "refusé : ce n'est pas l'appareil autorisé sous ce nom%s%s", "", "");
        else if (strcmp(e, "coupure") == 0) phrase(&f, "alerte", "tout coupé (%s)%s", detail, "");
        else if (strcmp(e, "session_arretee") == 0) phrase(&f, "alerte", "session arrêtée : %s%s", detail, "");
        else if (strcmp(e, "appareil_autorise") == 0) phrase(&f, "liste", "autorisé%s%s", detail[0] ? " : " : "", detail);
        else if (strcmp(e, "appareil_confiance") == 0) phrase(&f, "liste", "%s%s", detail, "");
        else if (strcmp(e, "appareil_retire") == 0) phrase(&f, "liste", "retiré de la liste%s%s", "", "");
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

/* ---------------------------------------------------------------- commandes */

static bool nom_valide(const char *nom) {
    size_t n = strlen(nom);
    return n > 0 && n < 64 && strspn(nom, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == n && nom[0] != '-';
}

static void noter(const char *evenement, const char *nom, const char *detail) {
    char chemin[PATH_MAX], quand[40];
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", chemin, sizeof(chemin));
    tsconnect_creer_parents(chemin);
    tsconnect_maintenant_iso(quand, sizeof(quand));
    char *ligne = tsc_ligne_journal(quand, evenement, nom, NULL, detail);
    FILE *f = ligne ? fopen(chemin, "a") : NULL;
    if (f) {
        fprintf(f, "%s\n", ligne);
        fclose(f);
    }
    tsc_liberer(ligne);
}

static const tr_ts_status_t *tailnet(void) {
    static tr_ts_status_t st;      /* gros : hors de la pile */
    return tr_tailscale_query(&st, TR_TS_DEFAULT_HTTPS_PORT) == 0 && st.running ? &st : NULL;
}

static int changer_liste(const char *prog, bool retirer, const char *nom, bool regarder) {
    if (!nom || !nom_valide(nom)) {
        fprintf(stderr, "Usage : %s %s <nom de l'appareil>%s\n", prog, retirer ? "retirer" : "autoriser", retirer ? "" : " [--regarder]");
        return 2;
    }
    char chemin[PATH_MAX], id[128] = "";
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", chemin, sizeof(chemin));
    char *avant = tsconnect_lire(chemin, 65536, false, NULL);
    if (!avant) avant = strdup(tsc_reglages_defaut());
    tr_jv_t *r = avant ? tr_json_parse(avant, strlen(avant)) : NULL;
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    bool deja = false;
    for (size_t i = 0; tr_jv_is_obj(app) && i < app->u.obj.count; ++i)
        if (strcasecmp(app->u.obj.pairs[i].key, nom) == 0 && compte(app->u.obj.pairs[i].val)) deja = true;
    tr_json_free(r);
    /* Un nouvel appareil doit exister sur le tailnet : son identifiant est retenu tout de suite, un autre qui prendrait son nom
     * est refusé. Les noms « lan-… » (réseau local) n'en ont pas. */
    const bool du_reseau_local = strncmp(nom, "lan-", 4) == 0;
    if (!retirer && !deja) {
        const tr_ts_status_t *st = tailnet();
        size_t trouves = 0;
        for (size_t i = 0; st && i < st->peer_count && i < TR_TS_MAX_PEERS; ++i) {
            char court[128];
            nom_court(&st->peers[i], court, sizeof(court));
            if (strcasecmp(court, nom) != 0) continue;
            trouves++;
            snprintf(id, sizeof(id), "%s", st->peers[i].id);
        }
        if (trouves == 0 && du_reseau_local) id[0] = '\0';
        else if (trouves != 1 || !id[0] || strlen(id) > 63) {
            free(avant);
            fprintf(stderr, st ? "« %s » n'est pas un appareil de ton tailnet (voir : %s liste).\n" : "Tailscale n'est pas connecté : impossible de vérifier « %s ».\n", nom, prog);
            return 1;
        }
    }
    tsc_liste_t res;
    char *apres = retirer ? tsconnect_reglages_retirer(avant, nom, &res) : tsconnect_reglages_autoriser(avant, nom, id, !regarder, &res);
    free(avant);
    if (!apres) {
        if (res == TSC_LISTE_ILLISIBLE) fprintf(stderr, "%s est illisible : corrige-le d'abord, rien n'a été changé.\n", chemin);
        else if (res == TSC_LISTE_PLEINE) fprintf(stderr, "La liste est pleine (%d appareils).\n", MAX_LISTE);
        else fprintf(stderr, "« %s » n'est pas sur la liste.\n", nom);
        return 1;
    }
    tsconnect_creer_parents(chemin);
    bool ecrit = tsconnect_remplacer(chemin, apres);
    free(apres);
    if (!ecrit) {
        fprintf(stderr, "Impossible d'écrire %s.\n", chemin);
        return 1;
    }
    noter(retirer ? "appareil_retire" : "appareil_autorise", nom, retirer ? NULL : regarder ? "regarder seulement" : "contrôle");
    printf("%s : %s.\n", nom, retirer ? "retiré, sa session se ferme s'il en a une" : regarder ? "autorisé à regarder seulement" : "autorisé");
    return 0;
}

/* L'identifiant Tailscale de `nom` : celui déjà épinglé, sinon celui du tailnet s'il n'y a qu'un appareil de ce nom. */
static bool trouver_id(const char *nom, char *id, size_t cap) {
    char chemin[PATH_MAX], court[128];
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/empreintes.json", chemin, sizeof(chemin));
    char *texte = tsconnect_lire(chemin, 65536, false, NULL);
    tr_jv_t *r = texte ? tr_json_parse(texte, strlen(texte)) : NULL;
    const bool abime = texte && !tr_jv_is_obj(r);
    id[0] = '\0';
    for (size_t i = 0; tr_jv_is_obj(r) && i < r->u.obj.count; ++i)
        if (strcasecmp(r->u.obj.pairs[i].key, nom) == 0) snprintf(id, cap, "%s", tr_jv_str(r->u.obj.pairs[i].val, ""));
    tr_json_free(r);
    free(texte);
    if (abime) return false;
    if (id[0]) return true;
    const tr_ts_status_t *st = tailnet();
    size_t trouves = 0;
    for (size_t i = 0; st && i < st->peer_count && i < TR_TS_MAX_PEERS; ++i) {
        nom_court(&st->peers[i], court, sizeof(court));
        if (strcasecmp(court, nom) != 0) continue;
        trouves++;
        snprintf(id, cap, "%s", st->peers[i].id);
    }
    return trouves == 1 && id[0] && strlen(id) < 64;
}

/* Ce PC ne demandait rien à personne et doit redemander à `nom` : l'accord redevient la règle, et les autres appareils de la liste
 * gardent leur entrée libre un par un. Celui dont l'identifiant est introuvable devra être accepté. */
static char *accord_un_par_un(const char *json, const char *nom) {
    char *texte = tsconnect_reglages_accord(json, true);
    tr_jv_t *r = tr_json_parse(json, strlen(json));
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    for (size_t i = 0; texte && tr_jv_is_obj(app) && i < app->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        char id[128] = "";
        if (!compte(p->val) || !nom_valide(p->key) || strcasecmp(p->key, nom) == 0 || strncasecmp(p->key, "lan-", 4) == 0) continue;
        if (!a_un_id(p->val) && !trouver_id(p->key, id, sizeof(id))) continue;
        tsc_liste_t res;
        char *plus = tsconnect_reglages_confiance(texte, p->key, id, true, &res);
        if (plus) free(texte), texte = plus;
    }
    tr_json_free(r);
    return texte;
}

int tsconnect_changer_confiance(const char *prog, const char *nom, bool sans_demander) {
    if (!nom || !nom_valide(nom)) {
        fprintf(stderr, "Usage : %s %s <nom de l'appareil>\n", prog, sans_demander ? "toujours" : "demander");
        return 2;
    }
    if (sans_demander && strncasecmp(nom, "lan-", 4) == 0) {
        fprintf(stderr, "Pas pour un appareil du réseau local : on n'y connaît que son adresse, un autre pourrait la prendre.\n");
        return 1;
    }
    char chemin[PATH_MAX], id[128] = "";
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", chemin, sizeof(chemin));
    char *avant = tsconnect_lire(chemin, 65536, false, NULL);
    tr_jv_t *r = avant ? tr_json_parse(avant, strlen(avant)) : NULL;
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    bool connu = false, epingle = false;
    for (size_t i = 0; tr_jv_is_obj(app) && i < app->u.obj.count; ++i) {
        const tr_jv_pair_t *p = &app->u.obj.pairs[i];
        if (strcasecmp(p->key, nom) == 0 && compte(p->val)) connu = true, epingle = a_un_id(p->val);
    }
    const bool pour_tous = tr_jv_is_obj(r) && !tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true);
    tr_json_free(r);
    if (connu && !sans_demander && pour_tous) {
        char *texte = accord_un_par_un(avant, nom);
        if (texte) free(avant), avant = texte;
    }
    if (connu && sans_demander && !epingle && !trouver_id(nom, id, sizeof(id))) {
        free(avant);
        fprintf(stderr, "Identifiant Tailscale de « %s » introuvable : Tailscale est-il connecté ? Rien n'a été changé.\n", nom);
        return 1;
    }
    tsc_liste_t res = TSC_LISTE_INCHANGEE;
    char *apres = avant ? tsconnect_reglages_confiance(avant, nom, id, sans_demander, &res) : NULL;
    free(avant);
    if (!apres) {
        if (res == TSC_LISTE_ILLISIBLE) fprintf(stderr, "%s est illisible : corrige-le d'abord, rien n'a été changé.\n", chemin);
        else fprintf(stderr, "« %s » n'est pas sur la liste : %s autoriser %s d'abord.\n", nom, prog, nom);
        return 1;
    }
    bool ecrit = tsconnect_remplacer(chemin, apres);
    free(apres);
    if (!ecrit) {
        fprintf(stderr, "Impossible d'écrire %s.\n", chemin);
        return 1;
    }
    noter("appareil_confiance", nom, sans_demander ? "entre sans demander" : "l'accord est de nouveau demandé");
    printf("%s : %s.\n", nom, sans_demander ? "toujours accepté, ce PC ne demandera plus" : "ce PC demandera de nouveau l'accord");
    return 0;
}

static void ecrire_duree(long long s) {
    if (s >= 3600) printf(" pendant %lld h %02lld", s / 3600, s / 60 % 60);
    else if (s >= 60) printf(" pendant %lld min", s / 60);
    else printf(" pendant %lld s", s);
}

int tsconnect_reglages_cli(int argc, char **argv) {
    if (argc < 2) return -1;
    const char *cmd = argv[1], *mot = NULL;
    bool retirer = strcmp(cmd, "retirer") == 0, autoriser = strcmp(cmd, "autoriser") == 0;
    bool liste = strcmp(cmd, "liste") == 0, historique = strcmp(cmd, "historique") == 0;
    bool toujours = strcmp(cmd, "toujours") == 0, demander = strcmp(cmd, "demander") == 0;
    if (!retirer && !autoriser && !liste && !historique && !toujours && !demander) return -1;
    bool json = false, regarder = false;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0 && (liste || historique)) json = true;
        else if (strcmp(argv[i], "--regarder") == 0 && autoriser) regarder = true;
        else if (argv[i][0] != '-' && !mot && !liste) mot = argv[i];
        else {
            fprintf(stderr, "Option inconnue : %s\n", argv[i]);
            return 2;
        }
    }
    if (toujours || demander) return tsconnect_changer_confiance(argv[0], mot, toujours);
    if (retirer || autoriser) return changer_liste(argv[0], retirer, mot, regarder);
    char chemin[PATH_MAX];
    if (historique) {
        tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", chemin, sizeof(chemin));
        char *journal = tsconnect_lire(chemin, 512 * 1024, true, NULL);
        long n = mot ? strtol(mot, NULL, 10) : 20;
        char *out = tsconnect_historique_json(journal, n > 0 ? (size_t)n : 20);
        free(journal);
        if (json) puts(out ? out : "{\"evenements\":[]}");
        else {
            tr_jv_t *r = out ? tr_json_parse(out, strlen(out)) : NULL;
            const tr_jv_t *l = tr_jv_get(r, "evenements");
            if (tr_jv_len(l) == 0) puts("Rien pour l'instant.");
            for (size_t i = 0; i < tr_jv_len(l); ++i) {
                const tr_jv_t *e = tr_jv_at(l, i);
                printf("  %.10s %.5s  %-20s %s", tr_jv_str(tr_jv_get(e, "quand"), ""), tr_jv_str(tr_jv_get(e, "quand"), "           ") + 11,
                       tr_jv_str(tr_jv_get(e, "appareil"), ""), tr_jv_str(tr_jv_get(e, "texte"), ""));
                if (tr_jv_bool(tr_jv_get(e, "en_cours"), false)) printf(", en ce moment");
                else if (tr_jv_get(e, "duree_s")) ecrire_duree(tr_jv_i64(tr_jv_get(e, "duree_s"), 0));
                if (tr_jv_get(e, "fois")) printf(", %d fois", (int)tr_jv_i64(tr_jv_get(e, "fois"), 1));
                putchar('\n');
            }
            tr_json_free(r);
        }
        free(out);
        return 0;
    }
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", chemin, sizeof(chemin));
    char *reglages = tsconnect_lire(chemin, 65536, false, NULL);
    char *out = tsconnect_liste_json(reglages, tailnet());
    free(reglages);
    if (json) puts(out ? out : "{\"appareils\":[]}");
    else {
        tr_jv_t *r = out ? tr_json_parse(out, strlen(out)) : NULL;
        const tr_jv_t *l = tr_jv_get(r, "appareils");
        for (size_t i = 0; i < tr_jv_len(l); ++i) {
            const tr_jv_t *a = tr_jv_at(l, i);
            bool ok = tr_jv_bool(tr_jv_get(a, "autorise"), false);
            printf("  %-26s %-9s %-10s %s%s\n", tr_jv_str(tr_jv_get(a, "nom"), ""), tr_jv_str(tr_jv_get(a, "os"), ""),
                   tr_jv_bool(tr_jv_get(a, "en_ligne"), false) ? "en ligne" : "hors ligne",
                   !ok ? "—" : tr_jv_bool(tr_jv_get(a, "controle"), false) ? "autorisé" : "regarder seulement",
                   ok && tr_jv_bool(tr_jv_get(a, "sans_demander"), false) ? ", sans demander" : "");
        }
        tr_json_free(r);
    }
    free(out);
    return 0;
}
