/*
 * TailscaleConnect — la garde. Voir tsconnect_garde.h pour le rôle de chaque fonction.
 *
 * État global unique (un hôte par processus) protégé par G.mu. Les réglages sont relus
 * dès que garde.json change. Rien ici ne modifie la mécanique de TailRemote : on
 * filtre en amont, on lit l'état des sessions, et on les ferme par les fonctions de
 * l'hôte prévues pour ça.
 */
#include "tsconnect_garde.h"

#include "tr_host_internal.h"
#include "tr_json.h"
#include "tr_proc.h"
#include "tr_settings.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_APPAREILS        32
#define MAX_SUIVIS           32
#define WHOIS_VALIDITE_MS    60000ULL
#define NOTIFICATION_VUE_MS  1500ULL     /* fermée plus vite, sans choix : personne ne l'a vue */
#define ATTENTE_ACCORD_MS    55000ULL
#define DUREE_REFUS_MS       120000ULL
#define JOURNAL_ANTI_REPET   60000ULL
#define BORDURE_SESSION      "{ colors = { \"rgba(e5484dff)\", \"rgba(ff9f43ff)\" }, angle = 45 }"

typedef struct {
    char nom[64];
    char id[64];           /* StableID Tailscale imposé par garde.json (facultatif) */
    bool controle;
} appareil_t;

typedef struct {
    char nom[64];
    char id[64];
} empreinte_t;

typedef enum { ACC_AUCUN = 0, ACC_ATTENTE, ACC_ACCORDE, ACC_REFUSE } etat_accord_t;

typedef struct {
    bool utilise;
    char ip[64];
    char nom[64];          /* nom Tailscale de l'appareil, "" si inconnu */
    char id[64];           /* StableID Tailscale (vide en réseau local) */
    char compte[128];
    uint64_t whois_ms;
    uint64_t vu_ms;
    etat_accord_t etat;
    uint64_t echeance_ms;  /* fin de validité de l'accord ou du refus */
    uint64_t journal_ms;   /* anti-répétition des refus « appareil inconnu » */
} suivi_t;

static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    bool pret;

    char chemin_config[PATH_MAX];
    char chemin_journal[PATH_MAX];
    char chemin_empreintes[PATH_MAX];
    struct timespec mtime_config;
    empreinte_t empreintes[MAX_APPAREILS];
    int n_empreintes;

    appareil_t appareils[MAX_APPAREILS];
    int n_appareils;
    bool accord_sur_le_pc;
    int duree_accord_min;
    bool reseau_local;
    bool verifier_maj;
    char cert_fichier[1024];
    char cert_cle[1024];

    suivi_t suivis[MAX_SUIVIS];

    tr_host_t *host;
    pthread_t veilleur;
    bool veilleur_lance;
    bool arret;
    char en_session[TR_MAX_SESSIONS][64];   /* IP des sessions connectées au dernier tour */
    int n_en_session;
    char bordure_origine[192];
    bool bordure_changee;
} G = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

/* ------------------------------------------------------------------ outils */

static void dossier_xdg(const char *var, const char *defaut, const char *sous, char *out, size_t cap) {
    const char *xdg = getenv(var);
    if (xdg && xdg[0] == '/') {
        snprintf(out, cap, "%s/%s", xdg, sous);
    } else {
        const char *home = getenv("HOME");
        snprintf(out, cap, "%s/%s/%s", home ? home : "/tmp", defaut, sous);
    }
}

static void creer_parents(const char *chemin) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", chemin);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0700);
            *p = '/';
        }
    }
}

static void maintenant_iso(char *out, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, cap, "%Y-%m-%dT%H:%M:%S%z", &tmv);
}

/* Appelé verrou tenu. */
static void journal(const char *evenement, const char *appareil, const char *ip, const char *detail) {
    if (!G.chemin_journal[0]) return;
    creer_parents(G.chemin_journal);
    FILE *f = fopen(G.chemin_journal, "a");
    if (!f) return;
    char quand[40];
    maintenant_iso(quand, sizeof(quand));
    tr_jb_t jb;
    tr_jb_init(&jb, 256);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_str(&jb, "quand", quand);
    tr_jb_kv_str(&jb, "evenement", evenement);
    tr_jb_kv_str(&jb, "appareil", appareil && appareil[0] ? appareil : "inconnu");
    if (ip && ip[0]) tr_jb_kv_str(&jb, "ip", ip);
    if (detail && detail[0]) tr_jb_kv_str(&jb, "detail", detail);
    tr_jb_obj_end(&jb);
    size_t len = 0;
    char *ligne = tr_jb_take(&jb, &len);
    if (ligne) {
        fwrite(ligne, 1, len, f);
        fputc('\n', f);
        free(ligne);
    }
    fclose(f);
}

/* Banc d'essai : TSCONNECT_BANC_SILENCE=1 n'affiche rien sur l'écran (ni notification ni bordure). */
static bool banc_silencieux(void) {
#ifdef TSCONNECT_BANC_ESSAI
    const char *v = getenv("TSCONNECT_BANC_SILENCE");
    return v && v[0] == '1';
#else
    return false;
#endif
}

static void notifier(const char *titre, const char *corps, bool urgent) {
    if (banc_silencieux()) return;
    const char *argv[] = {
        "notify-send", "-a", "TailscaleConnect", "-u", urgent ? "critical" : "normal",
        "--", titre, corps, NULL
    };
    (void)tr_proc_spawn_detached(argv, NULL);
}

/* ---------------------------------------------------------------- réglages */

static const char REGLAGES_DEFAUT[] =
    "{\n"
    "  \"appareils\": {},\n"
    "  \"accord_sur_le_pc\": true,\n"
    "  \"duree_accord_min\": 240,\n"
    "  \"reseau_local\": false,\n"
    "  \"verifier_maj\": false\n"
    "}\n";

static void chemin_personnel(const char *ecrit, char *out, size_t cap) {
    const char *maison = getenv("HOME");
    if (ecrit[0] == '~' && ecrit[1] == '/' && maison) snprintf(out, cap, "%s%s", maison, ecrit + 1);
    else snprintf(out, cap, "%s", ecrit);
}

/* Appelé verrou tenu. Relit garde.json s'il a changé (ou s'il n'a jamais été lu). */
static void recharger_si_besoin(void) {
    struct stat st;
    if (stat(G.chemin_config, &st) != 0) {
        creer_parents(G.chemin_config);
        FILE *f = fopen(G.chemin_config, "wx");
        if (f) {
            fputs(REGLAGES_DEFAUT, f);
            fclose(f);
        }
        if (stat(G.chemin_config, &st) != 0) return;
    }
    if (G.pret && st.st_mtim.tv_sec == G.mtime_config.tv_sec &&
        st.st_mtim.tv_nsec == G.mtime_config.tv_nsec) {
        return;
    }
    FILE *f = fopen(G.chemin_config, "r");
    if (!f) return;
    char buf[16384];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    tr_jv_t *racine = tr_json_parse(buf, n);
    if (!tr_jv_is_obj(racine)) {
        tr_json_free(racine);
        if (!G.pret) {
            /* Fichier illisible au démarrage : on reste fermé (aucun appareil). */
            G.n_appareils = 0;
            G.accord_sur_le_pc = true;
            G.duree_accord_min = 240;
            G.reseau_local = false;
            G.verifier_maj = false;
            G.pret = true;
        }
        fprintf(stderr, "[tailscaleconnect] %s illisible : réglages précédents conservés\n", G.chemin_config);
        G.mtime_config = st.st_mtim;
        return;
    }
    G.n_appareils = 0;
    const tr_jv_t *app = tr_jv_get(racine, "appareils");
    if (tr_jv_is_obj(app)) {
        for (size_t i = 0; i < app->u.obj.count && G.n_appareils < MAX_APPAREILS; ++i) {
            const tr_jv_pair_t *p = &app->u.obj.pairs[i];
            if (!p->key || !p->key[0]) continue;
            appareil_t *a = &G.appareils[G.n_appareils++];
            snprintf(a->nom, sizeof(a->nom), "%s", p->key);
            a->controle = tr_jv_is_obj(p->val) ? tr_jv_bool(tr_jv_get(p->val, "controle"), true) : true;
            snprintf(a->id, sizeof(a->id), "%s", tr_jv_is_obj(p->val) ? tr_jv_str(tr_jv_get(p->val, "id"), "") : "");
        }
    }
    G.accord_sur_le_pc = tr_jv_bool(tr_jv_get(racine, "accord_sur_le_pc"), true);
    int64_t duree = tr_jv_i64(tr_jv_get(racine, "duree_accord_min"), 240);
    G.duree_accord_min = (int)(duree < 1 ? 1 : (duree > 7 * 24 * 60 ? 7 * 24 * 60 : duree));
    G.reseau_local = tr_jv_bool(tr_jv_get(racine, "reseau_local"), false);
    G.verifier_maj = tr_jv_bool(tr_jv_get(racine, "verifier_maj"), false);
    const tr_jv_t *cert = tr_jv_get(racine, "certificat");
    chemin_personnel(tr_jv_str(tr_jv_get(cert, "fichier"), ""), G.cert_fichier, sizeof(G.cert_fichier));
    chemin_personnel(tr_jv_str(tr_jv_get(cert, "cle"), ""), G.cert_cle, sizeof(G.cert_cle));
    tr_json_free(racine);
    G.mtime_config = st.st_mtim;
    G.pret = true;
}

bool tsconnect_garde_certificat(char *fichier, size_t cap_fichier, char *cle, size_t cap_cle) {
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    snprintf(fichier, cap_fichier, "%s", G.cert_fichier);
    snprintf(cle, cap_cle, "%s", G.cert_cle);
    bool present = G.cert_fichier[0] || G.cert_cle[0];
    pthread_mutex_unlock(&G.mu);
    return present;
}

static const appareil_t *appareil_par_nom(const char *nom) {
    if (!nom || !nom[0]) return NULL;
    for (int i = 0; i < G.n_appareils; ++i) {
        if (strcasecmp(G.appareils[i].nom, nom) == 0) return &G.appareils[i];
    }
    return NULL;
}

/* ----------------------------------------------------------- empreintes */

/*
 * Le nom d'un appareil Tailscale peut être changé par l'appareil lui-même ; son StableID non.
 * Au premier contact d'un appareil de la liste, on note son StableID (sauf si garde.json en
 * impose un) ; ensuite, un appareil qui porte ce nom avec un autre identifiant est refusé.
 */

/* Appelé verrou tenu. */
static void charger_empreintes(void) {
    G.n_empreintes = 0;
    FILE *f = fopen(G.chemin_empreintes, "r");
    if (!f) return;
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    tr_jv_t *r = tr_json_parse(buf, n);
    if (tr_jv_is_obj(r)) {
        for (size_t i = 0; i < r->u.obj.count && G.n_empreintes < MAX_APPAREILS; ++i) {
            const tr_jv_pair_t *p = &r->u.obj.pairs[i];
            const char *id = tr_jv_str(p->val, "");
            if (!p->key || !p->key[0] || !id[0]) continue;
            empreinte_t *e = &G.empreintes[G.n_empreintes++];
            snprintf(e->nom, sizeof(e->nom), "%s", p->key);
            snprintf(e->id, sizeof(e->id), "%s", id);
        }
    }
    tr_json_free(r);
}

/* Appelé verrou tenu. */
static void sauver_empreintes(void) {
    creer_parents(G.chemin_empreintes);
    char tmp[PATH_MAX + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", G.chemin_empreintes);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    tr_jb_t jb;
    tr_jb_init(&jb, 512);
    tr_jb_obj_begin(&jb);
    for (int i = 0; i < G.n_empreintes; ++i) tr_jb_kv_str(&jb, G.empreintes[i].nom, G.empreintes[i].id);
    tr_jb_obj_end(&jb);
    size_t len = 0;
    char *json = tr_jb_take(&jb, &len);
    if (json) {
        fwrite(json, 1, len, f);
        fputc('\n', f);
        free(json);
    }
    fclose(f);
    (void)rename(tmp, G.chemin_empreintes);
}

/* Appelé verrou tenu. Vrai si l'identifiant correspond à celui attendu pour ce nom. */
static bool empreinte_valide(const appareil_t *a, const char *nom, const char *id, const char *ip) {
    if (!id || !id[0]) return false;
    if (a->id[0]) return strcmp(a->id, id) == 0;
    for (int i = 0; i < G.n_empreintes; ++i) {
        if (strcasecmp(G.empreintes[i].nom, nom) == 0) return strcmp(G.empreintes[i].id, id) == 0;
    }
    if (G.n_empreintes >= MAX_APPAREILS) return false;
    empreinte_t *e = &G.empreintes[G.n_empreintes++];
    snprintf(e->nom, sizeof(e->nom), "%s", nom);
    snprintf(e->id, sizeof(e->id), "%s", id);
    sauver_empreintes();
    journal("empreinte_enregistree", nom, ip, id);
    return true;
}

/* ------------------------------------------------------------- identité */

/* Nom de l'appareil derrière une IP du tailnet : première étiquette du nom MagicDNS. */
static bool whois(const char *ip, char *nom, size_t cap_nom, char *id, size_t cap_id,
                  char *compte, size_t cap_compte) {
    nom[0] = '\0';
    id[0] = '\0';
    compte[0] = '\0';
#ifdef TSCONNECT_BANC_ESSAI
    /* Banc d'essai : TSCONNECT_BANC_WHOIS="100.64.0.9=telephone,100.64.0.10=nas/idnas" (id facultatif) */
    const char *banc = getenv("TSCONNECT_BANC_WHOIS");
    if (banc && banc[0]) {
        char copie[1024];
        snprintf(copie, sizeof(copie), "%s", banc);
        char *etat = NULL;
        for (char *tok = strtok_r(copie, ",", &etat); tok; tok = strtok_r(NULL, ",", &etat)) {
            char *eg = strchr(tok, '=');
            if (!eg) continue;
            *eg = '\0';
            if (strcmp(tok, ip) == 0) {
                char *barre = strchr(eg + 1, '/');
                if (barre) *barre = '\0';
                snprintf(nom, cap_nom, "%s", eg + 1);
                snprintf(id, cap_id, "%s", barre ? barre + 1 : nom);
                snprintf(compte, cap_compte, "banc-d-essai");
                return true;
            }
        }
        return false;
    }
#endif
    struct in6_addr a6;
    struct in_addr a4;
    if (inet_pton(AF_INET, ip, &a4) != 1 && inet_pton(AF_INET6, ip, &a6) != 1) return false;
    const char *argv[] = { "tailscale", "whois", "--json", ip, NULL };
    char *sortie = NULL;
    size_t len = 0;
    int code = -1;
    if (tr_proc_capture(argv, 4000, 256 * 1024, false, &sortie, &len, &code) != 0 || code != 0 || !sortie) {
        free(sortie);
        return false;
    }
    tr_jv_t *racine = tr_json_parse(sortie, len);
    free(sortie);
    const tr_jv_t *noeud = tr_jv_get(racine, "Node");
    const char *nom_dns = tr_jv_str(tr_jv_get(noeud, "Name"), "");
    const char *login = tr_jv_str(tr_jv_get(tr_jv_get(racine, "UserProfile"), "LoginName"), "");
    snprintf(id, cap_id, "%s", tr_jv_str(tr_jv_get(noeud, "StableID"), ""));
    size_t l = strcspn(nom_dns, ".");
    if (l > 0 && l < cap_nom) {
        memcpy(nom, nom_dns, l);
        nom[l] = '\0';
    }
    snprintf(compte, cap_compte, "%s", login);
    tr_json_free(racine);
    return nom[0] != '\0' && id[0] != '\0';
}

/* Appelé verrou tenu ; peut le relâcher le temps du `tailscale whois`. */
static suivi_t *suivi_pour_ip(const char *ip, bool direct) {
    uint64_t maintenant = tr_host_now_ms();
    suivi_t *s = NULL;
    suivi_t *libre = NULL;
    suivi_t *plus_ancien = NULL;
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *c = &G.suivis[i];
        if (c->utilise && strcmp(c->ip, ip) == 0) { s = c; break; }
        if (!c->utilise && !libre) libre = c;
        if (c->utilise && c->etat != ACC_ATTENTE && (!plus_ancien || c->vu_ms < plus_ancien->vu_ms)) plus_ancien = c;
    }
    if (!s) {
        s = libre ? libre : plus_ancien;
        if (!s) return NULL;
        memset(s, 0, sizeof(*s));
        s->utilise = true;
        snprintf(s->ip, sizeof(s->ip), "%s", ip);
    }
    s->vu_ms = maintenant;
    if (direct) {
        /* Réseau local : pas de whois possible, l'appareil s'appelle « lan-<ip> ». */
        snprintf(s->nom, sizeof(s->nom), "lan-%s", ip);
        for (char *p = s->nom; *p; ++p) if (*p == '.' || *p == ':') *p = '-';
        return s;
    }
    if (s->whois_ms == 0 || maintenant - s->whois_ms > WHOIS_VALIDITE_MS) {
        char nom[64], id[64], compte[128];
        char ip_copie[64];
        snprintf(ip_copie, sizeof(ip_copie), "%s", ip);
        pthread_mutex_unlock(&G.mu);
        bool ok = whois(ip_copie, nom, sizeof(nom), id, sizeof(id), compte, sizeof(compte));
        pthread_mutex_lock(&G.mu);
        /* L'entrée a pu être recyclée pendant le whois : on la retrouve. */
        if (!s->utilise || strcmp(s->ip, ip_copie) != 0) return suivi_pour_ip(ip_copie, direct);
        if (ok) {
            snprintf(s->nom, sizeof(s->nom), "%s", nom);
            snprintf(s->id, sizeof(s->id), "%s", id);
            snprintf(s->compte, sizeof(s->compte), "%s", compte);
        } else {
            s->nom[0] = '\0';
            s->id[0] = '\0';
        }
        s->whois_ms = tr_host_now_ms();
    }
    return s;
}

/* -------------------------------------------------------------- accord */

typedef struct {
    char ip[64];
    char nom[64];
    bool controle;
} demande_t;

/* Appelé verrou tenu, qu'il relâche en attendant. Aucun service de notifications (sway sans mako, serveur…) :
 * la demande reste ouverte jusqu'à son échéance, pour qu'on y réponde par la commande ou le widget. */
static void attendre_autre_reponse(const char *ip) {
    for (;;) {
        const suivi_t *s = NULL;
        for (int i = 0; i < MAX_SUIVIS; ++i) {
            if (G.suivis[i].utilise && strcmp(G.suivis[i].ip, ip) == 0) s = &G.suivis[i];
        }
        uint64_t maintenant = tr_host_now_ms();
        if (!s || s->etat != ACC_ATTENTE || G.arret || maintenant >= s->echeance_ms) return;
        uint64_t reste = s->echeance_ms - maintenant;
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        t.tv_sec += (time_t)(reste / 1000);
        t.tv_nsec += (long)(reste % 1000) * 1000000L;
        if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
        pthread_cond_timedwait(&G.cv, &G.mu, &t);
    }
}

static void *fil_notification(void *arg) {
    demande_t *d = (demande_t *)arg;
    char corps[256];
    snprintf(corps, sizeof(corps), "%s (%s) veut %s ce PC.", d->nom, d->ip,
             d->controle ? "voir et contrôler" : "voir");
    const char *argv[] = {
        "notify-send", "-a", "TailscaleConnect", "-u", "critical", "-t", "50000",
        "-A", "accepter=Accepter", "-A", "refuser=Refuser",
        "--", "TailscaleConnect : demande d'accès", corps, NULL
    };
    const char *argv_banc[] = { "sleep", "50", NULL };
    char *sortie = NULL;
    size_t len = 0;
    int code = -1;
    uint64_t affichee = tr_host_now_ms();
    int rc = tr_proc_capture(banc_silencieux() ? argv_banc : argv, (int)ATTENTE_ACCORD_MS + 5000, 4096,
                             false, &sortie, &len, &code);
    const char *choix = (rc == 0 && sortie) ? sortie : "";

    pthread_mutex_lock(&G.mu);
    /* Notification impossible, ou refermée aussitôt sans qu'on ait pu la voir (plein écran, « ne pas déranger ») :
     * ce n'est pas une absence de réponse. */
    bool jamais_vue = rc != 0 || code != 0 || (!choix[0] && tr_host_now_ms() - affichee < NOTIFICATION_VUE_MS);
    if (jamais_vue) attendre_autre_reponse(d->ip);
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &G.suivis[i];
        if (!s->utilise || strcmp(s->ip, d->ip) != 0 || s->etat != ACC_ATTENTE) continue;
        if (strncmp(choix, "accepter", 8) == 0) {
            s->etat = ACC_ACCORDE;
            s->echeance_ms = tr_host_now_ms() + (uint64_t)G.duree_accord_min * 60000ULL;
            journal("accorde", s->nom, s->ip, "notification");
        } else if (strncmp(choix, "refuser", 7) == 0) {
            s->etat = ACC_REFUSE;
            s->echeance_ms = tr_host_now_ms() + DUREE_REFUS_MS;
            journal("refuse", s->nom, s->ip, "notification");
        } else {
            s->etat = ACC_AUCUN;
            journal("sans_reponse", s->nom, s->ip, NULL);
        }
    }
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    free(sortie);
    free(d);
    return NULL;
}

/* Appelé verrou tenu. */
static void demander_accord(suivi_t *s, bool controle) {
    s->etat = ACC_ATTENTE;
    s->echeance_ms = tr_host_now_ms() + ATTENTE_ACCORD_MS;
    journal("accord_demande", s->nom, s->ip, NULL);
    demande_t *d = calloc(1, sizeof(*d));
    if (!d) return;
    snprintf(d->ip, sizeof(d->ip), "%s", s->ip);
    snprintf(d->nom, sizeof(d->nom), "%s", s->nom);
    d->controle = controle;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, fil_notification, d) != 0) {
        free(d);
        s->etat = ACC_AUCUN;
    }
    pthread_attr_destroy(&attr);
}

/* ------------------------------------------------------------ réponses */

static bool veut_html(const tailhttp_req_t *req) {
    return strncmp(req->path, "/api/", 5) != 0;
}

static void refuser(tailhttp_conn_t *conn, const tailhttp_req_t *req, int statut, const char *message) {
    if (veut_html(req)) {
        char page[1024];
        int n = snprintf(page, sizeof(page),
            "<!DOCTYPE html><html lang=\"fr\"><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>TailscaleConnect</title></head>"
            "<body style=\"background:#121113;color:#e8e6e3;font:16px system-ui,sans-serif;"
            "display:grid;place-items:center;height:100vh;margin:0\">"
            "<main style=\"max-width:28rem;padding:2rem;text-align:center\">"
            "<h1 style=\"font-weight:600;font-size:1.25rem\">TailscaleConnect</h1><p>%s</p></main></body></html>",
            message);
        tailhttp_send_bytes(conn, statut, "text/html; charset=utf-8", page,
                            n > 0 && (size_t)n < sizeof(page) ? (size_t)n : 0,
                            "Cache-Control: no-store\r\n");
    } else {
        tailhttp_send_error(conn, statut, message, "tailscaleconnect", false);
    }
}

static bool est_ressource_statique(const char *p) {
    if (strncmp(p, "/api/", 5) == 0) return false;
    if (strcmp(p, "/") == 0 || strcmp(p, "/index.html") == 0) return false;   /* état de l'hôte en ligne */
    if (strncmp(p, "/display/", 9) == 0) return false;
    if (strncmp(p, "/T/", 3) == 0 || strncmp(p, "/t/", 3) == 0) return false;
    return true;
}

/* Ce qu'un appareil « regarder seulement » n'a pas le droit de faire. */
static bool interdit_en_lecture_seule(const tailhttp_req_t *req) {
    if (strcmp(req->path, "/api/clipboard") == 0) return true;          /* lire ou écrire le presse-papiers */
    if (strcmp(req->path, "/api/drop-target") == 0) return true;        /* la sonde déplace le curseur */
    if (strcmp(req->method, "GET") == 0) return false;
    if (strcmp(req->path, "/api/offer") == 0) return false;
    if (strncmp(req->path, "/api/sessions/", 14) == 0) return false;
    return true;  /* envoi de fichiers, dépôt, réveil, écrans virtuels, sens du contrôle… */
}

/* ------------------------------------------------------ sessions & bordure */

static void appliquer_bordure(const char *table_lua) {
    char expr[512];
    snprintf(expr, sizeof(expr), "hl.config({ general = { col = { active_border = %s } } })", table_lua);
    const char *argv[] = { "hyprctl", "eval", expr, NULL };
    char *sortie = NULL;
    (void)tr_proc_capture(argv, 3000, 4096, true, &sortie, NULL, NULL);
    free(sortie);
}

static void bordure_session(bool active) {
    if (banc_silencieux()) return;
    if (active && !G.bordure_changee) {
        const char *argv[] = { "hyprctl", "getoption", "general:col.active_border", "-j", NULL };
        char *sortie = NULL;
        size_t len = 0;
        int code = -1;
        G.bordure_origine[0] = '\0';
        if (tr_proc_capture(argv, 3000, 8192, false, &sortie, &len, &code) == 0 && code == 0 && sortie) {
            tr_jv_t *r = tr_json_parse(sortie, len);
            const char *g = tr_jv_str(tr_jv_get(r, "gradient"), NULL);
            if (!g) g = tr_jv_str(tr_jv_get(r, "color"), NULL);
            if (g) (void)tsconnect_bordure_vers_lua(g, G.bordure_origine, sizeof(G.bordure_origine));
            tr_json_free(r);
        }
        free(sortie);
        if (G.bordure_origine[0]) {   /* on ne change rien si on ne sait pas remettre */
            appliquer_bordure(BORDURE_SESSION);
            G.bordure_changee = true;
        }
    } else if (!active && G.bordure_changee) {
        appliquer_bordure(G.bordure_origine);
        G.bordure_changee = false;
    }
}

static const char *nom_pour_ip(const char *ip) {
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        if (G.suivis[i].utilise && strcmp(G.suivis[i].ip, ip) == 0 && G.suivis[i].nom[0]) return G.suivis[i].nom;
    }
    return strcmp(ip, "127.0.0.1") == 0 || strcmp(ip, "::1") == 0 ? "ce PC" : ip;
}

/* Un tour de veille : expirations, sessions ouvertes / fermées, bordure. */
static void tour_de_veille(void) {
    char actuelles[TR_MAX_SESSIONS][64];
    int n = 0;
    tr_host_t *host = G.host;
    if (host) {
        pthread_mutex_lock(&host->mu);
        for (int i = 0; i < TR_MAX_SESSIONS; ++i) {
            tr_session_t *s = host->sessions[i];
            if (s && atomic_load(&s->connected) && n < TR_MAX_SESSIONS) {
                snprintf(actuelles[n++], 64, "%s", s->owner);
            }
        }
        pthread_mutex_unlock(&host->mu);
    }

    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    uint64_t maintenant = tr_host_now_ms();
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &G.suivis[i];
        if (!s->utilise) continue;
        if (s->etat == ACC_ACCORDE && maintenant > s->echeance_ms) {
            s->etat = ACC_AUCUN;
            journal("accord_expire", s->nom, s->ip, NULL);
        } else if (s->etat == ACC_REFUSE && maintenant > s->echeance_ms) {
            s->etat = ACC_AUCUN;
        }
    }
    for (int i = 0; i < n; ++i) {
        bool deja = false;
        for (int j = 0; j < G.n_en_session; ++j) if (strcmp(G.en_session[j], actuelles[i]) == 0) deja = true;
        if (!deja) {
            const char *nom = nom_pour_ip(actuelles[i]);
            journal("session_ouverte", nom, actuelles[i], NULL);
            char corps[192];
            snprintf(corps, sizeof(corps), "%s est connecté à ce PC. Pour tout couper : tailscaleconnect couper", nom);
            notifier("TailscaleConnect : session ouverte", corps, true);
        }
    }
    for (int j = 0; j < G.n_en_session; ++j) {
        bool reste = false;
        for (int i = 0; i < n; ++i) if (strcmp(G.en_session[j], actuelles[i]) == 0) reste = true;
        if (!reste) {
            const char *nom = nom_pour_ip(G.en_session[j]);
            journal("session_fermee", nom, G.en_session[j], NULL);
            notifier("TailscaleConnect : session terminée", nom, false);
        }
    }
    bool avant = G.n_en_session > 0;
    memcpy(G.en_session, actuelles, sizeof(actuelles));
    G.n_en_session = n;
    pthread_mutex_unlock(&G.mu);

    /* La bordure se change hors du verrou (hyprctl peut prendre un moment). */
    if (!avant && n > 0) bordure_session(true);
    else if (avant && n == 0) bordure_session(false);
}

static void *fil_veilleur(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&G.mu);
        bool arret = G.arret;
        pthread_mutex_unlock(&G.mu);
        if (arret) break;
        tour_de_veille();
        usleep(1000 * 1000);
    }
    return NULL;
}

static int couper_tout(tr_host_t *host) {
    tr_session_t *a_fermer[TR_MAX_SESSIONS];
    int n = 0;
    bool reveil = false;
    pthread_mutex_lock(&host->mu);
    for (int i = 0; i < TR_MAX_SESSIONS; ++i) {
        tr_session_t *s = host->sessions[i];
        if (s) {
            tr_host_detach_session_locked(host, s);
            a_fermer[n++] = s;
        }
    }
    if (n > 0) {
        tr_host_refresh_idle_inhibit_locked(host);
        reveil = tr_host_update_idle_state_locked(host);
    }
    pthread_mutex_unlock(&host->mu);
    if (n > 0) tr_host_sync_sleep_inhibit(host);
    for (int i = 0; i < n; ++i) tr_host_teardown_session_resources(a_fermer[i]);
    if (reveil) tr_host_wake_reaper(host);

    pthread_mutex_lock(&G.mu);
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        suivi_t *s = &G.suivis[i];
        if (s->utilise && s->etat != ACC_AUCUN) {
            s->etat = ACC_REFUSE;   /* pas de reconnexion silencieuse juste après une coupure */
            s->echeance_ms = tr_host_now_ms() + DUREE_REFUS_MS;
        }
    }
    char detail[32];
    snprintf(detail, sizeof(detail), "%d session(s)", n);
    journal("coupure", "ce PC", NULL, detail);
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    return n;
}

/* ------------------------------------------------------ routes locales */

static const char *nom_etat(etat_accord_t e) {
    switch (e) {
    case ACC_ATTENTE: return "en_attente";
    case ACC_ACCORDE: return "accorde";
    case ACC_REFUSE: return "refuse";
    default: return "aucun";
    }
}

static void route_locale(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req) {
    const char *route = req->path + strlen("/api/tailscaleconnect/");
    if (strcmp(req->method, "GET") == 0 && strcmp(route, "etat") == 0) {
        tr_jb_t jb;
        tr_jb_init(&jb, 1024);
        pthread_mutex_lock(&G.mu);
        recharger_si_besoin();
        uint64_t maintenant = tr_host_now_ms();
        tr_jb_obj_begin(&jb);
        tr_jb_kv_bool(&jb, "accord_sur_le_pc", G.accord_sur_le_pc);
        tr_jb_kv_int(&jb, "duree_accord_min", G.duree_accord_min);
        tr_jb_kv_bool(&jb, "reseau_local", G.reseau_local);
        tr_jb_kv_int(&jb, "sessions", G.n_en_session);
        tr_jb_kv_arr_begin(&jb, "appareils");
        for (int i = 0; i < G.n_appareils; ++i) {
            tr_jb_obj_begin(&jb);
            tr_jb_kv_str(&jb, "nom", G.appareils[i].nom);
            tr_jb_kv_bool(&jb, "controle", G.appareils[i].controle);
            tr_jb_obj_end(&jb);
        }
        tr_jb_arr_end(&jb);
        tr_jb_kv_arr_begin(&jb, "vus");
        for (int i = 0; i < MAX_SUIVIS; ++i) {
            const suivi_t *s = &G.suivis[i];
            if (!s->utilise) continue;
            tr_jb_obj_begin(&jb);
            tr_jb_kv_str(&jb, "nom", s->nom[0] ? s->nom : "inconnu");
            tr_jb_kv_str(&jb, "ip", s->ip);
            tr_jb_kv_str(&jb, "id", s->id);
            tr_jb_kv_str(&jb, "etat", nom_etat(s->etat));
            tr_jb_kv_bool(&jb, "autorise", appareil_par_nom(s->nom) != NULL);
            tr_jb_kv_int(&jb, "reste_s", s->echeance_ms > maintenant ? (int64_t)((s->echeance_ms - maintenant) / 1000) : 0);
            bool connecte = false;
            for (int j = 0; j < G.n_en_session; ++j) if (strcmp(G.en_session[j], s->ip) == 0) connecte = true;
            tr_jb_kv_bool(&jb, "connecte", connecte);
            tr_jb_obj_end(&jb);
        }
        tr_jb_arr_end(&jb);
        tr_jb_obj_end(&jb);
        pthread_mutex_unlock(&G.mu);
        size_t len = 0;
        char *json = tr_jb_take(&jb, &len);
        tailhttp_send_json(conn, 200, json, len, NULL);
        free(json);
        return;
    }
    if (strcmp(req->method, "POST") == 0 && strcmp(route, "couper") == 0) {
        int n = couper_tout(host);
        char json[64];
        int l = snprintf(json, sizeof(json), "{\"sessions_fermees\":%d}", n);
        tailhttp_send_json(conn, 200, json, (size_t)l, NULL);
        return;
    }
    if (strcmp(req->method, "POST") == 0 && strcmp(route, "decision") == 0) {
        tr_jv_t *corps = tr_json_parse(req->body ? req->body : "", req->body_len);
        const char *nom = tr_jv_str(tr_jv_get(corps, "appareil"), "");
        const char *decision = tr_jv_str(tr_jv_get(corps, "decision"), "");
        bool accepter = strcmp(decision, "accepter") == 0;
        bool refuse = strcmp(decision, "refuser") == 0;
        int n = 0;
        if (nom[0] && (accepter || refuse)) {
            pthread_mutex_lock(&G.mu);
            for (int i = 0; i < MAX_SUIVIS; ++i) {
                suivi_t *s = &G.suivis[i];
                if (!s->utilise || strcasecmp(s->nom, nom) != 0) continue;
                if (accepter && s->etat != ACC_ATTENTE) continue;   /* on n'accorde qu'une demande en cours */
                s->etat = accepter ? ACC_ACCORDE : ACC_REFUSE;
                s->echeance_ms = tr_host_now_ms() +
                    (accepter ? (uint64_t)G.duree_accord_min * 60000ULL : DUREE_REFUS_MS);
                journal(accepter ? "accorde" : "refuse", s->nom, s->ip, "commande");
                n++;
            }
            pthread_cond_broadcast(&G.cv);
            pthread_mutex_unlock(&G.mu);
        }
        tr_json_free(corps);
        char json[64];
        int l = snprintf(json, sizeof(json), "{\"appareils_modifies\":%d}", n);
        tailhttp_send_json(conn, 200, json, (size_t)l, NULL);
        return;
    }
    tailhttp_send_error(conn, 404, "Route TailscaleConnect inconnue.", "tailscaleconnect", false);
}

/* -------------------------------------------------------------- filtre */

bool tsconnect_garde_requete(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req,
                           bool direct, bool local, bool direct_authentifie) {
    bool route_tailscaleconnect = strncmp(req->path, "/api/tailscaleconnect/", 13) == 0;
    if (local) {
        if (route_tailscaleconnect) {
            route_locale(host, conn, req);
            return true;
        }
        return false;   /* le PC lui-même (panneau, CLI) : clé locale déjà vérifiée par l'hôte */
    }
    if (route_tailscaleconnect) {
        refuser(conn, req, 403, "Réservé à ce PC.");
        return true;
    }

    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    if (direct && !G.reseau_local) {
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 403, "L'accès par le réseau local est désactivé sur ce PC.");
        return true;
    }
    if (direct && !direct_authentifie) {
        pthread_mutex_unlock(&G.mu);
        return false;   /* page de connexion et jeton : gérés par l'hôte, rien d'exposé */
    }

    char ip[64];
    tr_host_get_caller_ip(host, req, direct, ip, sizeof(ip));
    suivi_t *s = suivi_pour_ip(ip, direct);
    if (!s) {
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 503, "Trop d'appareils suivis, réessayez dans un instant.");
        return true;
    }
    const appareil_t *a = appareil_par_nom(s->nom);
    if (!a) {
        uint64_t maintenant = tr_host_now_ms();
        if (maintenant - s->journal_ms > JOURNAL_ANTI_REPET || s->journal_ms == 0) {
            s->journal_ms = maintenant;
            journal("refuse_inconnu", s->nom, s->ip, req->path);
        }
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 403, "Cet appareil n'est pas autorisé à se connecter à ce PC.");
        return true;
    }
    if (!direct && !empreinte_valide(a, s->nom, s->id, s->ip)) {
        uint64_t maintenant = tr_host_now_ms();
        if (maintenant - s->journal_ms > JOURNAL_ANTI_REPET || s->journal_ms == 0) {
            s->journal_ms = maintenant;
            journal("empreinte_differente", s->nom, s->ip, s->id);
        }
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 403, "Cet appareil porte le nom d'un appareil autorisé, mais ce n'est pas lui.");
        return true;
    }
    bool controle = a->controle;

    if (est_ressource_statique(req->path)) {
        pthread_mutex_unlock(&G.mu);
        return false;   /* code de la page (js, css, icônes) : rien de privé */
    }
    if (!controle && interdit_en_lecture_seule(req)) {
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 403, "Cet appareil peut seulement regarder ce PC.");
        return true;
    }
    if (!G.accord_sur_le_pc) {
        pthread_mutex_unlock(&G.mu);
        return false;
    }

    uint64_t maintenant = tr_host_now_ms();
    if (s->etat == ACC_ACCORDE && maintenant < s->echeance_ms) {
        pthread_mutex_unlock(&G.mu);
        return false;
    }
    if (s->etat == ACC_REFUSE && maintenant < s->echeance_ms) {
        pthread_mutex_unlock(&G.mu);
        refuser(conn, req, 403, "Accès refusé sur le PC. Réessayez dans deux minutes.");
        return true;
    }
    if (s->etat != ACC_ATTENTE) demander_accord(s, controle);

    /* Attente de la décision (notification ou `tailscaleconnect accepter`). */
    char ip_attendue[64];
    snprintf(ip_attendue, sizeof(ip_attendue), "%s", s->ip);
    struct timespec limite;
    clock_gettime(CLOCK_REALTIME, &limite);
    limite.tv_sec += (time_t)(ATTENTE_ACCORD_MS / 1000ULL);
    etat_accord_t etat = ACC_ATTENTE;
    for (;;) {
        suivi_t *c = NULL;
        for (int i = 0; i < MAX_SUIVIS; ++i) {
            if (G.suivis[i].utilise && strcmp(G.suivis[i].ip, ip_attendue) == 0) c = &G.suivis[i];
        }
        etat = c ? c->etat : ACC_AUCUN;
        if (etat != ACC_ATTENTE || G.arret) break;
        if (pthread_cond_timedwait(&G.cv, &G.mu, &limite) == ETIMEDOUT) {
            etat = ACC_AUCUN;
            for (int i = 0; i < MAX_SUIVIS; ++i) {
                if (G.suivis[i].utilise && strcmp(G.suivis[i].ip, ip_attendue) == 0) etat = G.suivis[i].etat;
            }
            break;
        }
    }
    pthread_mutex_unlock(&G.mu);

    if (etat == ACC_ACCORDE) return false;
    if (etat == ACC_REFUSE) {
        refuser(conn, req, 403, "Accès refusé sur le PC.");
    } else {
        refuser(conn, req, 403, "Pas de réponse sur le PC. Rechargez la page pour redemander.");
    }
    return true;
}

bool tsconnect_garde_refuse_direct(tailhttp_conn_t *conn, const tailhttp_req_t *req) {
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    bool ouvert = G.reseau_local;
    pthread_mutex_unlock(&G.mu);
    if (ouvert) return false;
    refuser(conn, req, 403, "L'accès par le réseau local est désactivé sur ce PC.");
    return true;
}

bool tsconnect_garde_lecture_seule(const char *ip) {
    if (!ip || !ip[0]) return true;
    if (strcmp(ip, "127.0.0.1") == 0 || strcmp(ip, "::1") == 0) return false;   /* le PC lui-même */
    bool lecture_seule = true;   /* inconnu (entrée recyclée…) : aucune entrée clavier/souris */
    pthread_mutex_lock(&G.mu);
    for (int i = 0; i < MAX_SUIVIS; ++i) {
        const suivi_t *s = &G.suivis[i];
        if (!s->utilise || strcmp(s->ip, ip) != 0) continue;
        const appareil_t *a = appareil_par_nom(s->nom);
        lecture_seule = a ? !a->controle : true;   /* inconnu entre-temps : aucune entrée */
        break;
    }
    pthread_mutex_unlock(&G.mu);
    return lecture_seule;
}

bool tsconnect_garde_verifier_maj(void) {
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    bool v = G.verifier_maj;
    pthread_mutex_unlock(&G.mu);
    return v;
}

/* ---------------------------------------------------------- cycle de vie */

void tsconnect_garde_demarrer(tr_host_t *host) {
    pthread_mutex_lock(&G.mu);
    dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", G.chemin_config, sizeof(G.chemin_config));
    dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", G.chemin_journal, sizeof(G.chemin_journal));
    dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/empreintes.json", G.chemin_empreintes, sizeof(G.chemin_empreintes));
    charger_empreintes();
    recharger_si_besoin();
    G.host = host;
    G.arret = false;
    journal("demarrage", "ce PC", NULL, NULL);
    pthread_mutex_unlock(&G.mu);
    if (pthread_create(&G.veilleur, NULL, fil_veilleur, NULL) == 0) G.veilleur_lance = true;
    fprintf(stderr, "[tailscaleconnect] garde active : %s (%d appareil(s) autorisé(s))\n", G.chemin_config, G.n_appareils);
}

void tsconnect_garde_arreter(void) {
    pthread_mutex_lock(&G.mu);
    G.arret = true;
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    if (G.veilleur_lance) {
        pthread_join(G.veilleur, NULL);
        G.veilleur_lance = false;
    }
    bordure_session(false);
    pthread_mutex_lock(&G.mu);
    G.host = NULL;
    journal("arret", "ce PC", NULL, NULL);
    pthread_mutex_unlock(&G.mu);
}

/* ------------------------------------------------------------------ CLI */

static int appel_local(uint16_t port, const char *methode, const char *chemin, const char *corps,
                       char *reponse, size_t cap) {
    char cle[TR_LOCAL_KEY_HEX_LEN + 1] = {0};
    if (!tr_settings_read_local_key(cle, sizeof(cle))) {
        fprintf(stderr, "TailscaleConnect ne tourne pas (pas de clé locale).\n");
        return -1;
    }
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_in adr = { .sin_family = AF_INET, .sin_port = htons(port) };
    adr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&adr, sizeof(adr)) != 0) {
        close(fd);
        fprintf(stderr, "TailscaleConnect ne tourne pas sur le port %u.\n", (unsigned)port);
        return -1;
    }
    char requete[1024];
    size_t lc = corps ? strlen(corps) : 0;
    int lr = snprintf(requete, sizeof(requete),
                      "%s %s HTTP/1.0\r\nHost: 127.0.0.1:%u\r\nOrigin: http://127.0.0.1:%u\r\n"
                      "%s: %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n"
                      "Connection: close\r\n\r\n%s",
                      methode, chemin, (unsigned)port, (unsigned)port, TR_LOCAL_KEY_HEADER, cle,
                      lc, corps ? corps : "");
    if (lr <= 0 || (size_t)lr >= sizeof(requete) || send(fd, requete, (size_t)lr, 0) != lr) {
        close(fd);
        return -1;
    }
    size_t total = 0;
    ssize_t r;
    while (total + 1 < cap && (r = recv(fd, reponse + total, cap - 1 - total, 0)) > 0) total += (size_t)r;
    close(fd);
    reponse[total] = '\0';
    int statut = 0;
    (void)sscanf(reponse, "HTTP/%*s %d", &statut);
    char *debut = strstr(reponse, "\r\n\r\n");
    if (debut) memmove(reponse, debut + 4, strlen(debut + 4) + 1);
    return statut;
}

static void afficher_etat(const char *json) {
    tr_jv_t *r = tr_json_parse(json, strlen(json));
    if (!tr_jv_is_obj(r)) {
        puts(json);
        tr_json_free(r);
        return;
    }
    printf("Accord sur le PC : %s (valable %d min)\n",
           tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true) ? "oui" : "non",
           (int)tr_jv_i64(tr_jv_get(r, "duree_accord_min"), 0));
    printf("Réseau local : %s\n", tr_jv_bool(tr_jv_get(r, "reseau_local"), false) ? "autorisé" : "fermé");
    printf("Sessions en cours : %d\n", (int)tr_jv_i64(tr_jv_get(r, "sessions"), 0));
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    printf("Appareils autorisés (%zu) :\n", tr_jv_len(app));
    for (size_t i = 0; i < tr_jv_len(app); ++i) {
        const tr_jv_t *a = tr_jv_at(app, i);
        printf("  - %s%s\n", tr_jv_str(tr_jv_get(a, "nom"), "?"),
               tr_jv_bool(tr_jv_get(a, "controle"), true) ? "" : " (regarder seulement)");
    }
    const tr_jv_t *vus = tr_jv_get(r, "vus");
    if (tr_jv_len(vus) > 0) printf("Appareils vus :\n");
    for (size_t i = 0; i < tr_jv_len(vus); ++i) {
        const tr_jv_t *v = tr_jv_at(vus, i);
        printf("  - %s (%s) : %s%s%s\n", tr_jv_str(tr_jv_get(v, "nom"), "?"), tr_jv_str(tr_jv_get(v, "ip"), "?"),
               tr_jv_str(tr_jv_get(v, "etat"), "?"),
               tr_jv_bool(tr_jv_get(v, "autorise"), false) ? "" : ", pas sur la liste",
               tr_jv_bool(tr_jv_get(v, "connecte"), false) ? ", connecté" : "");
    }
    tr_json_free(r);
}

int tsconnect_cli(int argc, char **argv) {
    if (argc < 2) return -1;
    const char *cmd = argv[1];
    bool connue = strcmp(cmd, "couper") == 0 || strcmp(cmd, "accepter") == 0 ||
                  strcmp(cmd, "refuser") == 0 || strcmp(cmd, "garde") == 0;
    if (!connue) return -1;
    uint16_t port = 7442;
    const char *nom = NULL;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            long p = strtol(argv[++i], NULL, 10);
            if (p > 0 && p < 65536) port = (uint16_t)p;
        } else if (!nom && strcmp(argv[i], "--json") != 0) {
            nom = argv[i];
        }
    }
    char reponse[65536];
    int statut;
    if (strcmp(cmd, "couper") == 0) {
        statut = appel_local(port, "POST", "/api/tailscaleconnect/couper", "{}", reponse, sizeof(reponse));
        if (statut != 200) return 1;
        tr_jv_t *r = tr_json_parse(reponse, strlen(reponse));
        printf("Tout est coupé : %d session(s) fermée(s). Les accords en cours sont retirés.\n",
               (int)tr_jv_i64(tr_jv_get(r, "sessions_fermees"), 0));
        tr_json_free(r);
        return 0;
    }
    if (strcmp(cmd, "garde") == 0) {
        bool json = false;
        for (int i = 2; i < argc; ++i) if (strcmp(argv[i], "--json") == 0) json = true;
        if (json) {
            /* Pour le widget de la barre : toujours un JSON sur la sortie, même TailscaleConnect arrêté. */
            int e = dup(2);
            int nul = open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (nul >= 0) { dup2(nul, 2); close(nul); }
            statut = appel_local(port, "GET", "/api/tailscaleconnect/etat", NULL, reponse, sizeof(reponse));
            if (e >= 0) { dup2(e, 2); close(e); }
            if (statut != 200) {
                puts("{\"actif\":false}");
                return 0;
            }
            tr_jv_t *r = tr_json_parse(reponse, strlen(reponse));
            if (!tr_jv_is_obj(r)) {
                tr_json_free(r);
                puts("{\"actif\":false}");
                return 0;
            }
            tr_json_free(r);
            printf("{\"actif\":true,\"etat\":%s}\n", reponse);
            return 0;
        }
        statut = appel_local(port, "GET", "/api/tailscaleconnect/etat", NULL, reponse, sizeof(reponse));
        if (statut != 200) return 1;
        afficher_etat(reponse);
        return 0;
    }
    if (!nom || !nom[0] || strlen(nom) > 63 || strchr(nom, '"') || strchr(nom, '\\')) {
        fprintf(stderr, "Usage : %s %s <nom-de-l-appareil>\n", argv[0], cmd);
        return 2;
    }
    char corps[160];
    snprintf(corps, sizeof(corps), "{\"appareil\":\"%s\",\"decision\":\"%s\"}", nom, cmd);
    statut = appel_local(port, "POST", "/api/tailscaleconnect/decision", corps, reponse, sizeof(reponse));
    if (statut != 200) return 1;
    tr_jv_t *r = tr_json_parse(reponse, strlen(reponse));
    int n = (int)tr_jv_i64(tr_jv_get(r, "appareils_modifies"), 0);
    tr_json_free(r);
    if (n == 0) {
        printf("Aucune demande en cours pour « %s ».\n", nom);
        return 1;
    }
    printf("%s : %s.\n", nom, strcmp(cmd, "accepter") == 0 ? "accès accordé" : "accès refusé");
    return 0;
}
