#include "tsc_garde.h"
#include "tsc_langue.h"

#include "tr_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_APPAREILS      32
#define MAX_SUIVIS         32
#define MAX_SESSIONS       16
#define JOURNAL_REPET_MS   60000
#define ABSENCE_MS         30000
#define DUREE_MAX_MIN      (7 * 24 * 60)

typedef struct {
    char nom[64];
    char id[64];               /* identifiant imposé par garde.json (facultatif) */
    bool controle;
    bool sans_demander;        /* appareil de confiance : il entre sans accord sur le PC */
} appareil_t;

typedef struct {
    char nom[64];
    char id[64];
} empreinte_t;

typedef struct {
    bool utilise;
    char ip[64];
    char nom[64];
    char id[64];
    uint64_t vu_ms;
    tsc_etat_t etat;
    uint64_t echeance_ms;
    uint64_t journal_ms;       /* anti-répétition des refus */
    uint32_t demande;
    bool reseau_local;
    bool regarder;             /* accord donné pour regarder seulement ; vaut jusqu'au prochain accord */
    bool limite;               /* accord d'une durée choisie : la session s'arrête avec lui */
    bool termine;              /* cette durée est passée */
    uint64_t absente_ms;       /* depuis quand elle ne répond plus ; 0 : elle est là */
    bool admise;               /* sa session en cours s'est ouverte avec un accord valable : elle peut lui survivre */
} suivi_t;

struct tsc_garde {
    bool regle;                /* garde.json a été lu au moins une fois */
    appareil_t appareils[MAX_APPAREILS];
    int n_appareils;
    bool accord_sur_le_pc;
    int duree_accord_min;
    bool reseau_local;
    bool verifier_maj;

    empreinte_t empreintes[MAX_APPAREILS];
    int n_empreintes;
    bool empreintes_changees;
    bool empreintes_illisibles;

    suivi_t suivis[MAX_SUIVIS];
    uint32_t derniere_demande;
    char en_session[MAX_SESSIONS][64];
    int n_en_session;

    tsc_journal_fn journal;
    void *donnees;
};

/* ------------------------------------------------------------- petits outils */

static void copier(char *dst, size_t cap, const char *src) {
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = '\0';
}

static int minuscule(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static bool meme_nom(const char *a, const char *b) {
    while (*a && *b) if (minuscule((unsigned char)*a++) != minuscule((unsigned char)*b++)) return false;
    return *a == *b;
}

static bool commence(const char *s, const char *debut) { return strncmp(s, debut, strlen(debut)) == 0; }

static bool finit(const char *s, const char *fin) {
    size_t l = strlen(s), f = strlen(fin);
    return l >= f && strcmp(s + l - f, fin) == 0;
}

static bool est_ce_pc(const char *ip) { return strcmp(ip, "127.0.0.1") == 0 || strcmp(ip, "::1") == 0; }

static void noter(tsc_garde_t *g, const char *evenement, const char *appareil, const char *ip, const char *detail) {
    if (g->journal) g->journal(g->donnees, evenement, appareil && appareil[0] ? appareil : "inconnu", ip, detail);
}

tsc_garde_t *tsc_garde_creer(void) {
    tsc_garde_t *g = calloc(1, sizeof(*g));
    if (!g) return NULL;
    g->accord_sur_le_pc = true;
    g->duree_accord_min = 240;
    return g;
}

void tsc_garde_detruire(tsc_garde_t *g) { free(g); }
void tsc_liberer(char *texte) { free(texte); }

void tsc_garde_journal(tsc_garde_t *g, tsc_journal_fn fn, void *donnees) {
    g->journal = fn;
    g->donnees = donnees;
}

char *tsc_ligne_journal(const char *quand, const char *evenement, const char *appareil, const char *ip, const char *detail) {
    tr_jb_t jb;
    tr_jb_init(&jb, 256);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_str(&jb, "quand", quand ? quand : "");
    tr_jb_kv_str(&jb, "evenement", evenement ? evenement : "");
    tr_jb_kv_str(&jb, "appareil", appareil && appareil[0] ? appareil : "inconnu");
    if (ip && ip[0]) tr_jb_kv_str(&jb, "ip", ip);
    if (detail && detail[0]) tr_jb_kv_str(&jb, "detail", detail);
    tr_jb_obj_end(&jb);
    return tr_jb_take(&jb, NULL);
}

/* ------------------------------------------------------------------ réglages */

const char *tsc_reglages_defaut(void) {
    return "{\n"
           "  \"appareils\": {},\n"
           "  \"accord_sur_le_pc\": true,\n"
           "  \"duree_accord_min\": 240,\n"
           "  \"reseau_local\": false,\n"
           "  \"verifier_maj\": false\n"
           "}\n";
}

bool tsc_garde_regler(tsc_garde_t *g, const char *json, size_t longueur) {
    tr_jv_t *r = json ? tr_json_parse(json, longueur) : NULL;
    if (!tr_jv_is_obj(r)) {
        tr_json_free(r);
        return false;
    }
    g->n_appareils = 0;
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    if (tr_jv_is_obj(app)) {
        for (size_t i = 0; i < app->u.obj.count && g->n_appareils < MAX_APPAREILS; ++i) {
            const tr_jv_pair_t *p = &app->u.obj.pairs[i];
            /* Un nom trop long n'est pas raccourci : il pourrait devenir celui d'un autre appareil. */
            if (!p->key || !p->key[0] || strlen(p->key) >= sizeof(g->appareils[0].nom)) continue;
            /* « false » ou null à la place des droits : l'utilisateur a voulu retirer l'appareil. */
            if (!tr_jv_is_obj(p->val) && !(tr_jv_is_bool(p->val) && tr_jv_bool(p->val, false))) continue;
            const tr_jv_t *droit = tr_jv_get(p->val, "controle");
            const char *id = tr_jv_str(tr_jv_get(p->val, "id"), "");
            if (strlen(id) >= sizeof(g->appareils[0].id)) continue;
            appareil_t *a = &g->appareils[g->n_appareils++];
            copier(a->nom, sizeof(a->nom), p->key);
            copier(a->id, sizeof(a->id), id);
            /* Absent : contrôle. Présent mais pas un booléen (« "false" », 0) : regarder seulement. */
            a->controle = droit ? tr_jv_bool(droit, false) : true;
            /* Personne ne regardera son nom avant d'accepter : seulement avec un identifiant écrit ici, jamais sur un nom seul. */
            a->sans_demander = a->id[0] && tr_jv_bool(tr_jv_get(p->val, "sans_demander"), false);
        }
    }
    g->accord_sur_le_pc = tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true);
    int64_t d = tr_jv_i64(tr_jv_get(r, "duree_accord_min"), 240);
    g->duree_accord_min = (int)(d < 1 ? 1 : d > DUREE_MAX_MIN ? DUREE_MAX_MIN : d);
    g->reseau_local = tr_jv_bool(tr_jv_get(r, "reseau_local"), false);
    g->verifier_maj = tr_jv_bool(tr_jv_get(r, "verifier_maj"), false);
    g->regle = true;
    tr_json_free(r);
    return true;
}

bool tsc_garde_reseau_local(const tsc_garde_t *g) { return g->reseau_local; }
bool tsc_garde_verifier_maj(const tsc_garde_t *g) { return g->verifier_maj; }
int tsc_garde_nb_appareils(const tsc_garde_t *g) { return g->n_appareils; }

static const appareil_t *appareil_par_nom(const tsc_garde_t *g, const char *nom) {
    if (!nom || !nom[0]) return NULL;
    for (int i = 0; i < g->n_appareils; ++i) if (meme_nom(g->appareils[i].nom, nom)) return &g->appareils[i];
    return NULL;
}

/* Cet appareil entre-t-il sans accord ? Réglage du PC pour tous, ou de cet appareil-là. Jamais par le réseau local dans le second
 * cas : on n'y connaît qu'une adresse. */
static bool sans_accord(const tsc_garde_t *g, const suivi_t *s) {
    if (!g->accord_sur_le_pc) return true;
    const appareil_t *a = s->reseau_local ? NULL : appareil_par_nom(g, s->nom);
    return a && a->sans_demander && strcmp(a->id, s->id) == 0;
}

/* ---------------------------------------------------------------- empreintes */

void tsc_garde_lire_empreintes(tsc_garde_t *g, const char *json, size_t longueur) {
    g->n_empreintes = 0;
    g->empreintes_changees = false;
    g->empreintes_illisibles = false;
    tr_jv_t *r = json ? tr_json_parse(json, longueur) : NULL;
    if (tr_jv_is_obj(r)) {
        for (size_t i = 0; i < r->u.obj.count && g->n_empreintes < MAX_APPAREILS; ++i) {
            const tr_jv_pair_t *p = &r->u.obj.pairs[i];
            const char *id = tr_jv_str(p->val, "");
            if (!p->key || !p->key[0] || !id[0]) continue;
            empreinte_t *e = &g->empreintes[g->n_empreintes++];
            copier(e->nom, sizeof(e->nom), p->key);
            copier(e->id, sizeof(e->id), id);
        }
    } else if (json) {
        /* Un fichier abîmé ne vaut pas « aucune empreinte » : un autre appareil pourrait prendre un nom à neuf. */
        g->empreintes_illisibles = true;
        noter(g, "empreintes_illisibles", "ce PC", NULL, NULL);
    }
    tr_json_free(r);
}

char *tsc_garde_empreintes_a_ecrire(tsc_garde_t *g) {
    if (!g->empreintes_changees) return NULL;
    g->empreintes_changees = false;
    tr_jb_t jb;
    tr_jb_init(&jb, 256);
    tr_jb_obj_begin(&jb);
    for (int i = 0; i < g->n_empreintes; ++i) tr_jb_kv_str(&jb, g->empreintes[i].nom, g->empreintes[i].id);
    tr_jb_obj_end(&jb);
    return tr_jb_take(&jb, NULL);
}

/* Un appareil peut changer son nom Tailscale, pas son identifiant. Au premier contact d'un appareil de la liste, on
 * retient le sien ; un autre appareil qui prendrait ce nom est ensuite refusé. */
static bool empreinte_valide(tsc_garde_t *g, const appareil_t *a, const suivi_t *s) {
    if (!s->id[0]) return false;
    if (a->id[0]) return strcmp(a->id, s->id) == 0;
    if (g->empreintes_illisibles) return false;
    for (int i = 0; i < g->n_empreintes; ++i) {
        if (meme_nom(g->empreintes[i].nom, s->nom)) return strcmp(g->empreintes[i].id, s->id) == 0;
    }
    if (g->n_empreintes >= MAX_APPAREILS) return false;
    empreinte_t *e = &g->empreintes[g->n_empreintes++];
    copier(e->nom, sizeof(e->nom), s->nom);
    copier(e->id, sizeof(e->id), s->id);
    g->empreintes_changees = true;
    noter(g, "empreinte_enregistree", s->nom, s->ip, s->id);
    return true;
}

/* -------------------------------------------------------------------- suivis */

static suivi_t *suivi_par_ip(tsc_garde_t *g, const char *ip) {
    if (!ip || !ip[0]) return NULL;
    for (int i = 0; i < MAX_SUIVIS; ++i) if (g->suivis[i].utilise && strcmp(g->suivis[i].ip, ip) == 0) return &g->suivis[i];
    return NULL;
}

/* Deux adresses d'un même appareil Tailscale. */
static bool jumeaux(const suivi_t *a, const suivi_t *b) {
    return a->utilise && b->utilise && a->id[0] && strcmp(a->id, b->id) == 0 && meme_nom(a->nom, b->nom);
}

static bool en_session(const tsc_garde_t *g, const char *ip) {
    for (int i = 0; i < g->n_en_session; ++i) if (strcmp(g->en_session[i], ip) == 0) return true;
    return false;
}

static void vieillir(tsc_garde_t *g, suivi_t *s, uint64_t t) {
    if (s->etat == TSC_AUCUN || t < s->echeance_ms) return;
    if (s->etat == TSC_ACCORDE) noter(g, "accord_expire", s->nom, s->ip, NULL);
    else if (s->etat == TSC_EN_ATTENTE) noter(g, "sans_reponse", s->nom, s->ip, NULL);
    if (s->etat == TSC_ACCORDE && s->limite) s->termine = true;
    s->etat = TSC_AUCUN;
    s->echeance_ms = 0;
}

/* Place pour cette adresse. Jamais celle d'un appareil en attente, accordé, refusé ou en session : les faire oublier
 * suffirait à effacer un refus. */
static suivi_t *suivre(tsc_garde_t *g, const char *ip, uint64_t t) {
    suivi_t *s = suivi_par_ip(g, ip);
    if (s) return s;
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *c = &g->suivis[i];
        if (c->utilise) vieillir(g, c, t);
        if (c->utilise && (c->etat != TSC_AUCUN || en_session(g, c->ip))) continue;
        if (!s || !c->utilise || (s->utilise && c->vu_ms < s->vu_ms)) s = c;
        if (!c->utilise) break;
    }
    if (!s) return NULL;
    memset(s, 0, sizeof(*s));
    s->utilise = true;
    copier(s->ip, sizeof(s->ip), ip);
    return s;
}

static bool nom_de_reseau_local(const char *nom) { return (nom[0] | 32) == 'l' && (nom[1] | 32) == 'a' && (nom[2] | 32) == 'n' && nom[3] == '-'; }

/* Première étiquette du nom MagicDNS ; en réseau local, « lan-192-168-1-20 ». Faux si elle ne tient pas. */
static bool nom_court(const tsc_appelant_t *q, char *out, size_t cap) {
    out[0] = '\0';
    if (q->reseau_local) {
        if (strlen(q->ip) + 5 > cap) return false;
        snprintf(out, cap, "lan-%s", q->ip);
        for (char *p = out; *p; ++p) if (*p == '.' || *p == ':' || *p == '%') *p = '-';
        return true;
    }
    size_t n = q->nom ? strcspn(q->nom, ".") : 0;
    if (n == 0 || n >= cap) return false;
    memcpy(out, q->nom, n);
    out[n] = '\0';
    return true;
}

/* -------------------------------------------------------------------- routes */

/* Code de la page (scripts, styles, images) : rien de privé, chargé avant l'accord. Tout le reste attend, y compris « / »
 * qui contient l'état du PC. */
static bool est_code_de_la_page(const char *m, const char *c) {
    static const char *const FINS[] = { ".js", ".css", ".svg", ".png", ".ico", ".webmanifest", ".woff2" };
    if (strcmp(m, "GET") != 0 && strcmp(m, "HEAD") != 0) return false;
    if (c[0] != '/' || strstr(c, "//") || strstr(c, "..") || strchr(c, '\\') || strchr(c, '%')) return false;
    if (commence(c, "/api/") || commence(c, "/display/") || commence(c, "/T/") || commence(c, "/t/")) return false;
    if (commence(c, "/i18n/") && finit(c, ".json")) return true;
    for (size_t i = 0; i < sizeof(FINS) / sizeof(FINS[0]); ++i) if (finit(c, FINS[i])) return true;
    return false;
}

/* Réservé au PC lui-même, même pour un appareil accepté. Les mises à jour surtout : celles de TailRemote
 * remplaceraient cet hôte par un hôte sans garde. */
static bool reserve_au_pc(const char *c) {
    static const char *const R[] = { "/api/update", "/api/settings", "/api/direct", "/api/peers", "/api/tailscaleconnect" };
    for (size_t i = 0; i < sizeof(R) / sizeof(R[0]); ++i) {
        size_t l = strlen(R[i]);
        if (strncmp(c, R[i], l) == 0 && (c[l] == '\0' || c[l] == '/')) return true;
    }
    return false;
}

/* « Regarder seulement » : la liste de ce qui est permis, pas de ce qui est interdit. Une route ajoutée un jour par
 * TailRemote sera donc refusée tant qu'elle n'est pas écrite ici. */
static bool permis_pour_regarder(const char *m, const char *c) {
    bool lecture = strcmp(m, "GET") == 0 || strcmp(m, "HEAD") == 0;
    if (lecture) {
        if (strcmp(c, "/") == 0 || strcmp(c, "/index.html") == 0 || commence(c, "/display/")) return true;
        if (strcmp(c, "/api/status") == 0 || strcmp(c, "/api/device") == 0 || strcmp(c, "/api/control-state") == 0) return true;
        return commence(c, "/api/sessions/") && finit(c, "/stats");
    }
    if (strcmp(m, "DELETE") == 0) return commence(c, "/api/sessions/");      /* raccrocher */
    if (strcmp(m, "POST") != 0) return false;
    if (strcmp(c, "/api/offer") == 0) return true;
    return commence(c, "/api/sessions/") && (finit(c, "/audio") || finit(c, "/stream") || finit(c, "/display"));
}

/* ------------------------------------------------------------------ décision */

static tsc_decision_t refus(tsc_decision_t d, int statut, const char *message) {
    d.verdict = TSC_REFUSER;
    d.statut = statut;
    d.message = message;
    return d;
}

static void noter_refus(tsc_garde_t *g, suivi_t *s, uint64_t t, const char *evenement, const char *detail) {
    if (s->journal_ms != 0 && t - s->journal_ms < JOURNAL_REPET_MS) return;
    s->journal_ms = t ? t : 1;
    noter(g, evenement, s->nom, s->ip, detail);
}

/* L'accord en cours est-il « regarder seulement » ? Sans objet pour un appareil à qui on n'en demande pas. */
static bool regarde(const tsc_garde_t *g, const suivi_t *s) { return s->regarder && !sans_accord(g, s); }

static const char *pas_autorise(void) {
    return tsc_t("This device is not allowed to connect to this computer.", "Cet appareil n'est pas autorisé à se connecter à ce PC.");
}

tsc_decision_t tsc_garde_examiner(tsc_garde_t *g, uint64_t t, const tsc_appelant_t *q, const char *methode, const char *chemin) {
    tsc_decision_t d;
    memset(&d, 0, sizeof(d));
    if (!q || !q->ip || !q->ip[0] || strlen(q->ip) >= sizeof(g->suivis[0].ip) || !methode || !chemin) {
        return refus(d, 403, tsc_t("Unknown caller.", "Appelant inconnu."));
    }
    if (reserve_au_pc(chemin)) return refus(d, 403, tsc_t("Only available on this computer.", "Réservé à ce PC."));
    if (q->reseau_local && !g->reseau_local)
        return refus(d, 403, tsc_t("Local network access is turned off on this computer.", "L'accès par le réseau local est désactivé sur ce PC."));

    suivi_t *s = suivre(g, q->ip, t);
    if (!s) return refus(d, 503, tsc_t("Too many devices at once, try again in a moment.", "Trop d'appareils suivis, réessayez dans un instant."));
    s->vu_ms = t;
    vieillir(g, s, t);

    char nom[64];
    bool nomme = nom_court(q, nom, sizeof(nom));
    const char *id = q->reseau_local ? "" : q->id ? q->id : "";
    if (strlen(id) >= sizeof(s->id)) id = "";
    if (!nomme || (!q->reseau_local && !id[0])) {
        /* Tailscale ne sait pas (encore) qui c'est : refuser, sans rien oublier de ce qu'on savait de cette adresse. */
        noter_refus(g, s, t, "refuse_inconnu", chemin);
        return refus(d, 403, pas_autorise());
    }
    /* Même adresse, autre appareil (nœud supprimé puis adresse réattribuée) : son accord ne se transmet pas. */
    if (s->nom[0] && (strcmp(s->id, id) != 0 || !meme_nom(s->nom, nom)) && s->etat != TSC_REFUSE) {
        s->etat = TSC_AUCUN;
        s->echeance_ms = 0;
        s->regarder = s->limite = s->termine = s->admise = false;
    }
    s->reseau_local = q->reseau_local;
    copier(s->nom, sizeof(s->nom), nom);
    copier(s->id, sizeof(s->id), id);
    /* Le même appareil déjà connu par son autre adresse (IPv4 et IPv6) : une seule demande, un seul accord. */
    for (int i = 0; s->etat == TSC_AUCUN && i < MAX_SUIVIS; ++i) {
        suivi_t *j = &g->suivis[i];
        if (j == s || !jumeaux(j, s)) continue;
        vieillir(g, j, t);
        s->etat = j->etat;
        s->echeance_ms = j->echeance_ms;
        s->demande = j->demande;
        s->regarder = j->regarder;
        s->limite = j->limite;
    }
    copier(d.nom, sizeof(d.nom), s->nom);

    const appareil_t *a = appareil_par_nom(g, s->nom);
    if (!a) {
        noter_refus(g, s, t, "refuse_inconnu", chemin);
        return refus(d, 403, pas_autorise());
    }
    /* Une entrée du réseau local n'a pas d'identifiant : un appareil du tailnet qui se renomme ainsi ne doit pas la prendre. */
    if (!q->reseau_local && !a->id[0] && nom_de_reseau_local(s->nom)) {
        noter_refus(g, s, t, "empreinte_differente", s->id);
        return refus(d, 403, tsc_t("This device uses the name of a local network device, but it is not that device.", "Cet appareil porte le nom d'un appareil du réseau local, mais ce n'est pas lui."));
    }
    if (!q->reseau_local && !empreinte_valide(g, a, s)) {
        noter_refus(g, s, t, "empreinte_differente", s->id);
        return refus(d, 403, tsc_t("This device uses the name of an allowed device, but it is not that device.", "Cet appareil porte le nom d'un appareil autorisé, mais ce n'est pas lui."));
    }
    d.controle = a->controle && !(s->etat == TSC_ACCORDE && regarde(g, s));
    if (est_code_de_la_page(methode, chemin)) return d;
    if (!d.controle && !permis_pour_regarder(methode, chemin))
        return refus(d, 403, tsc_t("This device can only watch this computer.", "Cet appareil peut seulement regarder ce PC."));
    if (s->etat == TSC_REFUSE)
        return refus(d, 403, tsc_t("Refused on the computer. Try again in two minutes.", "Accès refusé sur le PC. Réessayez dans deux minutes."));
    if (sans_accord(g, s) || s->etat == TSC_ACCORDE) return d;
    d.verdict = TSC_ATTENDRE;
    if (s->etat == TSC_AUCUN) {
        s->etat = TSC_EN_ATTENTE;
        s->echeance_ms = t + TSC_ATTENTE_ACCORD_MS;
        d.demander = true;
        s->demande = ++g->derniere_demande;
        noter(g, "accord_demande", s->nom, s->ip, NULL);
    }
    d.demande = s->demande;
    return d;
}

static void decider(tsc_garde_t *g, suivi_t *s, uint64_t t, bool accepter, const tsc_accord_t *accord, const char *source) {
    int choisie = accord && accord->duree_min > 0 ? accord->duree_min : 0;
    if (choisie > DUREE_MAX_MIN) choisie = DUREE_MAX_MIN;
    bool regarder = accord && accord->regarder;
    uint64_t echeance = t + (accepter ? (uint64_t)(choisie ? choisie : g->duree_accord_min) * 60000U : TSC_DUREE_REFUS_MS);
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *j = &g->suivis[i];
        if (j != s && !jumeaux(j, s)) continue;
        j->etat = accepter ? TSC_ACCORDE : TSC_REFUSE;
        j->echeance_ms = echeance;
        if (!accepter) {
            j->admise = false;
            continue;
        }
        j->regarder = regarder;
        j->limite = choisie > 0;
        j->termine = false;
    }
    char detail[96], duree[24] = "";
    if (choisie) snprintf(duree, sizeof(duree), ", %d min", choisie);
    snprintf(detail, sizeof(detail), "%s%s%s", source ? source : "", accepter ? duree : "", accepter && regarder ? ", regarder seulement" : "");
    noter(g, accepter ? "accorde" : "refuse", s->nom, s->ip, detail);
}

tsc_etat_t tsc_garde_etat(tsc_garde_t *g, uint64_t t, const char *ip) {
    suivi_t *s = suivi_par_ip(g, ip);
    if (!s) return TSC_AUCUN;
    vieillir(g, s, t);
    /* On vient de choisir « ne plus demander » pendant que sa demande attendait : elle n'a plus d'objet. */
    if (s->etat == TSC_EN_ATTENTE && sans_accord(g, s)) decider(g, s, t, true, NULL, "sans demander");
    return s->etat;
}

static bool repondre(tsc_garde_t *g, uint64_t t, const char *ip, bool accepter, const tsc_accord_t *accord, const char *source) {
    if (tsc_garde_etat(g, t, ip) != TSC_EN_ATTENTE) return false;
    decider(g, suivi_par_ip(g, ip), t, accepter, accord, source);
    return true;
}

bool tsc_garde_repondre(tsc_garde_t *g, uint64_t t, const char *ip, bool accepter, const char *source) {
    return repondre(g, t, ip, accepter, NULL, source);
}

bool tsc_garde_accorder(tsc_garde_t *g, uint64_t t, const char *ip, const tsc_accord_t *accord, const char *source) {
    return repondre(g, t, ip, true, accord, source);
}

bool tsc_garde_demande_en_cours(tsc_garde_t *g, uint64_t t, const char *ip, uint32_t demande) {
    return tsc_garde_etat(g, t, ip) == TSC_EN_ATTENTE && suivi_par_ip(g, ip)->demande == demande;
}

void tsc_garde_sans_reponse(tsc_garde_t *g, uint64_t t, const char *ip) {
    if (tsc_garde_etat(g, t, ip) != TSC_EN_ATTENTE) return;
    suivi_t *s = suivi_par_ip(g, ip);
    for (int i = 0; i < MAX_SUIVIS; ++i) if (&g->suivis[i] != s && jumeaux(&g->suivis[i], s)) g->suivis[i].etat = TSC_AUCUN;
    s->echeance_ms = t;
    vieillir(g, s, t);
}

static int repondre_nom(tsc_garde_t *g, uint64_t t, const char *nom, bool accepter, const tsc_accord_t *accord, const char *source) {
    int n = 0;
    for (int i = 0; nom && nom[0] && i < MAX_SUIVIS; ++i) {
        suivi_t *s = &g->suivis[i];
        if (!s->utilise || !meme_nom(s->nom, nom)) continue;
        vieillir(g, s, t);
        if (accepter && s->etat != TSC_EN_ATTENTE) continue;
        bool deja = false;
        for (int j = 0; j < i; ++j) if (jumeaux(&g->suivis[j], s) && g->suivis[j].etat == (accepter ? TSC_ACCORDE : TSC_REFUSE)) deja = true;
        if (deja && s->etat == (accepter ? TSC_ACCORDE : TSC_REFUSE)) continue;
        decider(g, s, t, accepter, accord, source);
        n++;
    }
    return n;
}

int tsc_garde_repondre_nom(tsc_garde_t *g, uint64_t t, const char *nom, bool accepter, const char *source) {
    return repondre_nom(g, t, nom, accepter, NULL, source);
}

int tsc_garde_accorder_nom(tsc_garde_t *g, uint64_t t, const char *nom, const tsc_accord_t *accord, const char *source) {
    return repondre_nom(g, t, nom, true, accord, source);
}

/* Cet appareil a-t-il encore le droit d'être là ? Accord en cours, ou session ouverte pendant un accord. Une requête acceptée puis
 * retenue par l'appelant ne passe donc pas une coupure ou un refus, même terminée longtemps après. */
static bool en_regle(const tsc_garde_t *g, const suivi_t *s) {
    if (s->etat == TSC_REFUSE) return false;
    if (sans_accord(g, s)) return true;
    return !s->termine && (s->etat == TSC_ACCORDE || s->admise);
}

bool tsc_garde_regarder_seulement(const tsc_garde_t *g, const char *ip) {
    if (!ip || !ip[0]) return true;
    if (est_ce_pc(ip)) return false;
    const suivi_t *s = suivi_par_ip((tsc_garde_t *)g, ip);
    const appareil_t *a = s ? appareil_par_nom(g, s->nom) : NULL;
    return !a || !a->controle || regarde(g, s) || !en_regle(g, s);
}

/* ------------------------------------------------------------------ sessions */

static const char *nom_de(tsc_garde_t *g, const char *ip) {
    const suivi_t *s = suivi_par_ip(g, ip);
    return s && s->nom[0] ? s->nom : est_ce_pc(ip) ? "ce PC" : ip;
}

void tsc_garde_tour(tsc_garde_t *g, uint64_t t, const char *const *ips, int n) {
    for (int i = 0; i < MAX_SUIVIS; ++i) if (g->suivis[i].utilise) vieillir(g, &g->suivis[i], t);
    char actuelles[MAX_SESSIONS][64];
    int m = 0;
    for (int i = 0; i < n && m < MAX_SESSIONS; ++i) {
        bool double_ = false;
        for (int j = 0; ips[i] && j < m; ++j) if (strcmp(actuelles[j], ips[i]) == 0) double_ = true;
        if (ips[i] && ips[i][0] && !double_) copier(actuelles[m++], 64, ips[i]);
    }
    for (int i = 0; i < m; ++i) if (!en_session(g, actuelles[i])) noter(g, "session_ouverte", nom_de(g, actuelles[i]), actuelles[i], NULL);
    for (int j = 0; j < g->n_en_session; ++j) {
        bool reste = false;
        for (int i = 0; i < m; ++i) if (strcmp(g->en_session[j], actuelles[i]) == 0) reste = true;
        suivi_t *s = reste ? NULL : suivi_par_ip(g, g->en_session[j]);
        if (s) s->absente_ms = t ? t : 1;
        if (!reste) noter(g, "session_fermee", nom_de(g, g->en_session[j]), g->en_session[j], NULL);
    }
    for (int i = 0; i < m; ++i) {
        suivi_t *s = suivi_par_ip(g, actuelles[i]);
        if (!s) continue;
        s->absente_ms = 0;
        if (sans_accord(g, s) || s->etat == TSC_ACCORDE) s->admise = true;
    }
    /* Un téléphone qui change de réseau revient en quelques secondes ; au-delà, la session suivante devra être acceptée. */
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &g->suivis[i];
        if (s->utilise && s->absente_ms && t - s->absente_ms > ABSENCE_MS) s->admise = false, s->absente_ms = 0;
    }
    if (m) memcpy(g->en_session, actuelles, (size_t)m * sizeof(actuelles[0]));
    g->n_en_session = m;
}

bool tsc_garde_session_permise(const tsc_garde_t *g, const char *ip) {
    if (!ip || !ip[0]) return false;
    if (est_ce_pc(ip)) return true;
    const suivi_t *s = suivi_par_ip((tsc_garde_t *)g, ip);
    if (!s || !appareil_par_nom(g, s->nom) || (s->reseau_local && !g->reseau_local)) return false;
    return en_regle(g, s);
}

void tsc_garde_noter_arret(tsc_garde_t *g, const char *ip) {
    const suivi_t *s = suivi_par_ip(g, ip);
    noter(g, "session_arretee", nom_de(g, ip), ip, !s || !appareil_par_nom(g, s->nom) ? "plus sur la liste" : s->etat == TSC_REFUSE ? "refusé sur le PC"
          : s->termine ? "durée écoulée" : "réseau local fermé");
}

int tsc_garde_nb_sessions(const tsc_garde_t *g) { return g->n_en_session; }

void tsc_garde_couper(tsc_garde_t *g, uint64_t t, int fermees) {
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &g->suivis[i];
        bool concerne = s->utilise && (sans_accord(g, s) || s->etat != TSC_AUCUN || s->admise || en_session(g, s->ip));
        s->admise = false;
        if (!concerne) continue;
        s->etat = TSC_REFUSE;      /* pas de reconnexion silencieuse juste après */
        s->echeance_ms = t + TSC_DUREE_REFUS_MS;
    }
    char detail[32];
    snprintf(detail, sizeof(detail), "%d session(s)", fermees);
    noter(g, "coupure", "ce PC", NULL, detail);
}

char *tsc_garde_etat_json(tsc_garde_t *g, uint64_t t) {
    static const char *const NOMS[] = { "aucun", "en_attente", "accorde", "refuse" };
    tr_jb_t jb;
    tr_jb_init(&jb, 1024);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_bool(&jb, "accord_sur_le_pc", g->accord_sur_le_pc);
    tr_jb_kv_int(&jb, "duree_accord_min", g->duree_accord_min);
    tr_jb_kv_bool(&jb, "reseau_local", g->reseau_local);
    tr_jb_kv_int(&jb, "sessions", g->n_en_session);
    tr_jb_kv_arr_begin(&jb, "appareils");
    for (int i = 0; i < g->n_appareils; ++i) {
        tr_jb_obj_begin(&jb);
        tr_jb_kv_str(&jb, "nom", g->appareils[i].nom);
        tr_jb_kv_bool(&jb, "controle", g->appareils[i].controle);
        tr_jb_kv_bool(&jb, "sans_demander", g->appareils[i].sans_demander);
        tr_jb_obj_end(&jb);
    }
    tr_jb_arr_end(&jb);
    tr_jb_kv_arr_begin(&jb, "vus");
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &g->suivis[i];
        if (!s->utilise) continue;
        vieillir(g, s, t);
        tr_jb_obj_begin(&jb);
        tr_jb_kv_str(&jb, "nom", s->nom[0] ? s->nom : "inconnu");
        tr_jb_kv_str(&jb, "ip", s->ip);
        tr_jb_kv_str(&jb, "id", s->id);
        tr_jb_kv_str(&jb, "etat", NOMS[s->etat]);
        tr_jb_kv_bool(&jb, "autorise", appareil_par_nom(g, s->nom) != NULL);
        tr_jb_kv_int(&jb, "reste_s", s->echeance_ms > t ? (int64_t)((s->echeance_ms - t) / 1000U) : 0);
        tr_jb_kv_bool(&jb, "connecte", en_session(g, s->ip));
        tr_jb_kv_bool(&jb, "regarder", regarde(g, s));
        tr_jb_kv_bool(&jb, "limite", s->etat == TSC_ACCORDE && s->limite);
        tr_jb_obj_end(&jb);
    }
    tr_jb_arr_end(&jb);
    tr_jb_obj_end(&jb);
    return tr_jb_take(&jb, NULL);
}
