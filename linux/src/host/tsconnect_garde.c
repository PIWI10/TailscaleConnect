/*
 * TailscaleConnect — la garde. Voir tsconnect_garde.h pour le rôle de chaque fonction.
 *
 * État global unique (un hôte par processus) protégé par G.mu. Les réglages sont relus
 * dès que garde.json change. Rien ici ne modifie la mécanique de TailRemote : on
 * filtre en amont, on lit l'état des sessions, et on les ferme par les fonctions de
 * l'hôte prévues pour ça.
 */
#include "tsconnect_garde.h"
#include "tsconnect_fichiers.h"
#include "tsconnect_reglages.h"
#include "capture/tr_portal_session.h"
#include "x11/tsconnect_x11.h"

#include "tr_host_internal.h"
#include "tr_json.h"
#include "tr_proc.h"
#include "tr_settings.h"
#include "tsc_garde.h"
#include "tsc_langue.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define MAX_IDENTITES        32
#define WHOIS_VALIDITE_MS    60000ULL
#define NOTIFICATION_VUE_MS  1500ULL     /* fermée plus vite, sans choix : personne ne l'a vue */
#define BORDURE_SESSION      "{ colors = { \"rgba(e5484dff)\", \"rgba(ff9f43ff)\" }, angle = 45 }"

/* Réponse de `tailscale whois` gardée une minute. */
typedef struct {
    char ip[64];
    char nom[64];
    char id[64];
    uint64_t quand_ms;     /* 0 : libre */
} identite_t;

/* Les décisions sont dans shared/tsconnect/tsc_garde.c, communes aux trois systèmes. Ici : fichiers, whois,
 * notifications, bordure, attentes et routes locales. */
static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    tsc_garde_t *g;

    char chemin_config[PATH_MAX];
    char chemin_journal[PATH_MAX];
    char chemin_empreintes[PATH_MAX];
    struct timespec mtime_config;
    char cert_fichier[1024];
    char cert_cle[1024];

    identite_t identites[MAX_IDENTITES];

    tr_host_t *host;
    pthread_t veilleur;
    bool veilleur_lance;
    bool arret;
    char bordure_origine[192];
    bool bordure_changee;
} G = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

/* ------------------------------------------------------------------ outils */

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

/* Journal de la garde commune ; appelé verrou tenu. */
static void journal(void *donnees, const char *evenement, const char *appareil, const char *ip, const char *detail) {
    (void)donnees;
    if (strcmp(evenement, "session_ouverte") == 0) {
        char corps[192];
        snprintf(corps, sizeof(corps), tsc_t("%s is connected to this computer. To disconnect everyone: tailscaleconnect disconnect",
                                             "%s est connecté à ce PC. Pour tout couper : tailscaleconnect couper"), tsc_journal_traduit(appareil));
        /* Sous Cinnamon et GNOME, une notification urgente reste jusqu'au clic et retient les suivantes : elle cacherait la
         * prochaine demande d'accès. Le cadre rouge ou l'indicateur du bureau suffisent à dire que la session dure. */
        notifier(tsc_t("TailscaleConnect: session open", "TailscaleConnect : session ouverte"), corps, getenv("HYPRLAND_INSTANCE_SIGNATURE") != NULL);
    } else if (strcmp(evenement, "session_fermee") == 0) {
        notifier(tsc_t("TailscaleConnect: session ended", "TailscaleConnect : session terminée"), tsc_journal_traduit(appareil), false);
    }
    if (!G.chemin_journal[0]) return;
    tsconnect_creer_parents(G.chemin_journal);
    FILE *f = fopen(G.chemin_journal, "a");
    if (!f) return;
    char quand[40];
    tsconnect_maintenant_iso(quand, sizeof(quand));
    char *ligne = tsc_ligne_journal(quand, evenement, appareil, ip, detail);
    if (ligne) fprintf(f, "%s\n", ligne);
    tsc_liberer(ligne);
    fclose(f);
}

/* ---------------------------------------------------------------- réglages */

static void chemin_personnel(const char *ecrit, char *out, size_t cap) {
    const char *maison = getenv("HOME");
    if (ecrit[0] == '~' && ecrit[1] == '/' && maison) snprintf(out, cap, "%s%s", maison, ecrit + 1);
    else snprintf(out, cap, "%s", ecrit);
}

/* Appelé verrou tenu. La garde existe toujours après cet appel ; sans réglages lisibles, elle n'autorise personne. */
static void recharger_si_besoin(void) {
    if (!G.g) {
        G.g = tsc_garde_creer();
        if (!G.g) abort();       /* plus de mémoire : s'arrêter plutôt que tourner sans garde */
        tsc_garde_journal(G.g, journal, NULL);
    }
    if (!G.chemin_config[0]) return;
    struct stat st;
    if (stat(G.chemin_config, &st) != 0) {
        tsconnect_creer_parents(G.chemin_config);
        FILE *f = fopen(G.chemin_config, "wx");
        if (f) {
            fputs(tsc_reglages_defaut(), f);
            fclose(f);
        }
        if (stat(G.chemin_config, &st) != 0) return;
    }
    if (st.st_mtim.tv_sec == G.mtime_config.tv_sec && st.st_mtim.tv_nsec == G.mtime_config.tv_nsec) return;
    FILE *f = fopen(G.chemin_config, "r");
    if (!f) return;
    char buf[16384];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    G.mtime_config = st.st_mtim;
    if (!tsc_garde_regler(G.g, buf, n)) {
        fprintf(stderr, tsc_t("[tailscaleconnect] %s cannot be read: previous settings kept\n",
                              "[tailscaleconnect] %s illisible : réglages précédents conservés\n"), G.chemin_config);
        return;
    }
    tr_jv_t *racine = tr_json_parse(buf, n);
    const tr_jv_t *cert = tr_jv_get(racine, "certificat");
    chemin_personnel(tr_jv_str(tr_jv_get(cert, "fichier"), ""), G.cert_fichier, sizeof(G.cert_fichier));
    chemin_personnel(tr_jv_str(tr_jv_get(cert, "cle"), ""), G.cert_cle, sizeof(G.cert_cle));
    tr_json_free(racine);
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

/* Appelé verrou tenu. */
static void charger_empreintes(void) {
    FILE *f = fopen(G.chemin_empreintes, "r");
    if (!f) {
        if (errno == ENOENT) return;
        tsc_garde_lire_empreintes(G.g, "", 0);      /* là, mais illisible : on n'épingle personne à neuf */
        fprintf(stderr, tsc_t("[tailscaleconnect] %s cannot be read: devices are refused until it is repaired or deleted\n",
                              "[tailscaleconnect] %s illisible : appareils refusés tant qu'il n'est pas réparé ou supprimé\n"), G.chemin_empreintes);
        return;
    }
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    tsc_garde_lire_empreintes(G.g, buf, n);
}

/* Appelé verrou tenu. */
static void sauver_empreintes(void) {
    char *json = tsc_garde_empreintes_a_ecrire(G.g);
    if (!json) return;
    tsconnect_creer_parents(G.chemin_empreintes);
    char tmp[PATH_MAX + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", G.chemin_empreintes);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "%s\n", json);
        if (fclose(f) == 0) (void)rename(tmp, G.chemin_empreintes);
    }
    tsc_liberer(json);
}

/* ------------------------------------------------------------- identité */

/* Nom de l'appareil derrière une IP du tailnet : première étiquette du nom MagicDNS. */
static bool whois(const char *ip, char *nom, size_t cap_nom, char *id, size_t cap_id) {
    nom[0] = '\0';
    id[0] = '\0';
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
    snprintf(id, cap_id, "%s", tr_jv_str(tr_jv_get(noeud, "StableID"), ""));
    size_t l = strcspn(nom_dns, ".");
    if (l > 0 && l < cap_nom) {
        memcpy(nom, nom_dns, l);
        nom[l] = '\0';
    }
    tr_json_free(racine);
    return nom[0] != '\0' && id[0] != '\0';
}

/* Appelé verrou tenu, relâché le temps du `tailscale whois`. Nom et identifiant vides si l'appareil est inconnu. */
static void identifier(const char *ip, char nom[64], char id[64]) {
    uint64_t t = tr_host_now_ms();
    for (int i = 0; i < MAX_IDENTITES; ++i) {
        const identite_t *c = &G.identites[i];
        if (!c->quand_ms || strcmp(c->ip, ip) != 0 || t - c->quand_ms > WHOIS_VALIDITE_MS) continue;
        memcpy(nom, c->nom, 64);
        memcpy(id, c->id, 64);
        return;
    }
    pthread_mutex_unlock(&G.mu);
    bool ok = whois(ip, nom, 64, id, 64);
    pthread_mutex_lock(&G.mu);
    if (!ok) nom[0] = id[0] = '\0';
    identite_t *place = &G.identites[0];
    for (int i = 0; i < MAX_IDENTITES; ++i) {
        identite_t *c = &G.identites[i];
        if (c->quand_ms && strcmp(c->ip, ip) == 0) { place = c; break; }
        if (c->quand_ms < place->quand_ms) place = c;
    }
    snprintf(place->ip, sizeof(place->ip), "%s", ip);
    memcpy(place->nom, nom, 64);
    memcpy(place->id, id, 64);
    place->quand_ms = tr_host_now_ms();
}

/* -------------------------------------------------------------- accord */

typedef struct {
    char ip[64];
    char nom[64];
    bool controle;
    uint32_t numero;
} demande_t;

extern char **environ;

/* La demande attend-elle encore une réponse ? */
static bool demande_ouverte(const demande_t *d) {
    pthread_mutex_lock(&G.mu);
    bool oui = !G.arret && tsc_garde_demande_en_cours(G.g, tr_host_now_ms(), d->ip, d->numero);
    pthread_mutex_unlock(&G.mu);
    return oui;
}

static void fermer_notification(const char *numero) {
    if (!numero[0] || strspn(numero, "0123456789") != strlen(numero)) return;
    const char *argv[] = { "busctl", "--user", "call", "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                           "org.freedesktop.Notifications", "CloseNotification", "u", numero, NULL };
    (void)tr_proc_spawn_detached(argv, NULL);
}

static bool ouvrir_terminal(int *maitre, int *esclave) {
    char nom[64];
    *maitre = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (*maitre < 0) return false;
    *esclave = grantpt(*maitre) == 0 && unlockpt(*maitre) == 0 && ptsname_r(*maitre, nom, sizeof(nom)) == 0
        ? open(nom, O_RDWR | O_NOCTTY | O_CLOEXEC) : -1;
    struct termios t;
    if (*esclave >= 0 && tcgetattr(*esclave, &t) == 0) {
        cfmakeraw(&t);      /* pas de \r ajouté */
        if (tcsetattr(*esclave, TCSANOW, &t) == 0) return true;
    }
    if (*esclave >= 0) close(*esclave);
    close(*maitre);
    return false;
}

/* Lance la notification et attend un choix. Répondu ailleurs (widget, commande) ou demande dépassée : elle se ferme.
 * `choix` reçoit l'action cliquée, vide sinon. Faux si la notification n'a pas pu s'afficher. */
static bool demander_par_notification(const demande_t *d, const char *const *argv, char *choix, size_t cap) {
    choix[0] = '\0';
    /* Pseudo-terminal plutôt que tube : sinon la version de notify-send d'Ubuntu et de Mint garde le numéro pour la fin. */
    int maitre = -1, esclave = -1;
    if (!ouvrir_terminal(&maitre, &esclave)) return false;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, esclave, STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclosefrom_np(&actions, 3);      /* ni nos ports ni nos sessions */
    pid_t pid = -1;
    int rc = posix_spawnp(&pid, argv[0], &actions, NULL, (char *const *)(uintptr_t)argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(esclave);
    if (rc != 0) {
        close(maitre);
        return false;
    }
    /* notify-send écrit d'abord le numéro de la notification (-p), puis l'action choisie. */
    char sortie[256];
    size_t n = 0;
    bool fermee = false;
    int tours_apres = 0;
    for (;;) {
        struct pollfd p = { .fd = maitre, .events = POLLIN };
        int r = poll(&p, 1, 200);
        if (r > 0) {
            ssize_t lu = read(maitre, sortie + n, sizeof(sortie) - 1 - n);
            if (lu <= 0) break;      /* EIO : le programme est parti */
            n += (size_t)lu;
            if (n == sizeof(sortie) - 1) break;
        }
        sortie[n] = '\0';
        if (!fermee && !demande_ouverte(d)) {
            fermee = true;
            char *ligne = strchr(sortie, '\n');
            if (ligne) {
                *ligne = '\0';
                fermer_notification(sortie);
                *ligne = '\n';
            }
        }
        if (fermee && ++tours_apres > 10) {      /* le bureau ne l'a pas fermée : ne pas attendre plus */
            kill(pid, SIGTERM);
            break;
        }
    }
    close(maitre);
    int etat = 0;
    while (waitpid(pid, &etat, 0) < 0 && errno == EINTR) { }
    sortie[n] = '\0';
    char *suite = strchr(sortie, '\n');
    if (suite) snprintf(choix, cap, "%.*s", (int)strcspn(suite + 1, "\n"), suite + 1);
    return WIFEXITED(etat) && WEXITSTATUS(etat) == 0 && suite != NULL;
}

static void *fil_notification(void *arg) {
    demande_t *d = (demande_t *)arg;
    char corps[256], choix[32];
    snprintf(corps, sizeof(corps), d->controle ? tsc_t("%s (%s) wants to see and control this computer.", "%s (%s) veut voir et contrôler ce PC.")
                                               : tsc_t("%s (%s) wants to see this computer.", "%s (%s) veut voir ce PC."), d->nom, d->ip);
    const char *titre = tsc_t("TailscaleConnect: access request", "TailscaleConnect : demande d'accès");
    /* GNOME n'affiche que les trois premiers boutons. */
    const char *argv[] = {
        "notify-send", "-p", "-a", "TailscaleConnect", "-u", "critical", "-t", "50000",
        "-A", tsc_t("accepter=Accept", "accepter=Accepter"), "-A", tsc_t("refuser=Refuse", "refuser=Refuser"), "-A", "quart=15 min",
        d->controle ? "-A" : "--", d->controle ? tsc_t("regarder=Watch", "regarder=Regarder") : titre,
        d->controle ? "--" : corps, d->controle ? titre : NULL, corps, NULL
    };
    const char *argv_banc[] = { "sh", "-c", "echo 0; exec sleep 50", NULL };
    uint64_t affichee = tr_host_now_ms();
    bool montree = demander_par_notification(d, banc_silencieux() ? argv_banc : argv, choix, sizeof(choix));
    /* Notification impossible (aucun service), ou refermée aussitôt sans qu'on ait pu la voir (plein écran, « ne pas
     * déranger ») : ce n'est pas une absence de réponse. La demande reste ouverte jusqu'à son échéance, pour la
     * commande et le widget. */
    bool jamais_vue = !montree || (!choix[0] && tr_host_now_ms() - affichee < NOTIFICATION_VUE_MS);

    pthread_mutex_lock(&G.mu);
    uint64_t t = tr_host_now_ms();
    /* Une notification attardée ne répond pas à la demande suivante du même appareil. */
    if (tsc_garde_demande_en_cours(G.g, t, d->ip, d->numero)) {
        const tsc_accord_t quart = { 15, false }, regarder = { 0, true };
        if (strcmp(choix, "accepter") == 0) tsc_garde_repondre(G.g, t, d->ip, true, "notification");
        else if (strcmp(choix, "quart") == 0) tsc_garde_accorder(G.g, t, d->ip, &quart, "notification");
        else if (strcmp(choix, "regarder") == 0) tsc_garde_accorder(G.g, t, d->ip, &regarder, "notification");
        else if (strcmp(choix, "refuser") == 0) tsc_garde_repondre(G.g, t, d->ip, false, "notification");
        else if (!jamais_vue) tsc_garde_sans_reponse(G.g, t, d->ip);
    }
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    free(d);
    return NULL;
}

/* Appelé verrou tenu. Sans fenêtre possible, la demande reste ouverte pour la commande et le widget. */
static void demander_accord(const char *ip, const tsc_decision_t *decision) {
    demande_t *d = calloc(1, sizeof(*d));
    if (!d) return;
    snprintf(d->ip, sizeof(d->ip), "%s", ip);
    snprintf(d->nom, sizeof(d->nom), "%s", decision->nom);
    d->controle = decision->controle;
    d->numero = decision->demande;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, fil_notification, d) != 0) free(d);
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
            "<!DOCTYPE html><html lang=\"%s\"><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>TailscaleConnect</title></head>"
            "<body style=\"background:#121113;color:#e8e6e3;font:16px system-ui,sans-serif;"
            "display:grid;place-items:center;height:100vh;margin:0\">"
            "<main style=\"max-width:28rem;padding:2rem;text-align:center\">"
            "<h1 style=\"font-weight:600;font-size:1.25rem\">TailscaleConnect</h1><p>%s</p></main></body></html>",
            tsc_langue_code(), message);
        tailhttp_send_bytes(conn, statut, "text/html; charset=utf-8", page,
                            n > 0 && (size_t)n < sizeof(page) ? (size_t)n : 0,
                            "Cache-Control: no-store\r\n");
    } else {
        tailhttp_send_error(conn, statut, message, "tailscaleconnect", false);
    }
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
#ifdef TSCONNECT_BANC_ESSAI
    if (getenv("TSCONNECT_BANC_SANS_BORDURE")) return;      /* notifications essayées sur un bus à part, écran intact */
#endif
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

/* Ferme les sessions de cette adresse, ou toutes si ip est NULL. Renvoie leur nombre. */
static int fermer_sessions(tr_host_t *host, const char *ip) {
    tr_session_t *a_fermer[TR_MAX_SESSIONS];
    int n = 0;
    bool reveil = false;
    pthread_mutex_lock(&host->mu);
    for (int i = 0; i < TR_MAX_SESSIONS; ++i) {
        tr_session_t *s = host->sessions[i];
        if (s && (!ip || strcmp(s->owner, ip) == 0)) {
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
    return n;
}

/* Un tour de veille : expirations, sessions ouvertes / fermées, bordure. */
static void tour_de_veille(void) {
    char actuelles[TR_MAX_SESSIONS][64];
    const char *ips[TR_MAX_SESSIONS];
    int n = 0;
    tr_host_t *host = G.host;
    if (host) {
        pthread_mutex_lock(&host->mu);
        for (int i = 0; i < TR_MAX_SESSIONS; ++i) {
            tr_session_t *s = host->sessions[i];
            if (!s || !atomic_load(&s->connected)) continue;
            snprintf(actuelles[n], sizeof(actuelles[n]), "%s", s->owner);
            ips[n] = actuelles[n];
            n++;
        }
        pthread_mutex_unlock(&host->mu);
    }
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    bool avant = tsc_garde_nb_sessions(G.g) > 0;
    tsc_garde_tour(G.g, tr_host_now_ms(), ips, n);
    /* Retiré de la liste, refusé, ou accès limité arrivé à son terme : la session s'arrête, l'image aussi. */
    char a_fermer[TR_MAX_SESSIONS][64];
    int nf = 0;
    for (int i = 0; i < n; ++i) if (!tsc_garde_session_permise(G.g, ips[i])) memcpy(a_fermer[nf++], actuelles[i], sizeof(a_fermer[0]));
    pthread_cond_broadcast(&G.cv);       /* une demande vient peut-être d'expirer */
    pthread_mutex_unlock(&G.mu);

    for (int i = 0; i < nf; ++i) {
        if (fermer_sessions(host, a_fermer[i]) == 0) continue;      /* deux sessions de la même adresse : déjà fait */
        pthread_mutex_lock(&G.mu);
        tsc_garde_noter_arret(G.g, a_fermer[i]);
        pthread_mutex_unlock(&G.mu);
    }

    /* La bordure se change hors du verrou (hyprctl peut prendre un moment). */
#ifdef TSCONNECT_X11
    if ((avant != 0) != (n != 0) && !banc_silencieux() && tsconnect_x11_session()) tsconnect_x11_cadre(n > 0);
#endif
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
    tsconnect_portail_renoncer();
    int n = fermer_sessions(host, NULL);
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    tsc_garde_couper(G.g, tr_host_now_ms(), n);
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    return n;
}

/* ------------------------------------------------------ routes locales */

static void route_locale(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req) {
    const char *route = req->path + strlen("/api/tailscaleconnect/");
    if (strcmp(req->method, "GET") == 0 && strcmp(route, "etat") == 0) {
        pthread_mutex_lock(&G.mu);
        recharger_si_besoin();
        char *json = tsc_garde_etat_json(G.g, tr_host_now_ms());
        pthread_mutex_unlock(&G.mu);
        if (json) tailhttp_send_json(conn, 200, json, strlen(json), NULL);
        else tailhttp_send_error(conn, 500, tsc_t("State unavailable.", "État indisponible."), "tailscaleconnect", false);
        tsc_liberer(json);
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
        int n = 0;
        if (accepter || strcmp(decision, "refuser") == 0) {
            pthread_mutex_lock(&G.mu);
            recharger_si_besoin();
            const tsc_accord_t accord = { (int)tr_jv_i64(tr_jv_get(corps, "duree_min"), 0), tr_jv_bool(tr_jv_get(corps, "regarder"), false) };
            n = accepter ? tsc_garde_accorder_nom(G.g, tr_host_now_ms(), nom, &accord, "commande")
                         : tsc_garde_repondre_nom(G.g, tr_host_now_ms(), nom, false, "commande");
            pthread_cond_broadcast(&G.cv);
            pthread_mutex_unlock(&G.mu);
        }
        tr_json_free(corps);
        char json[64];
        int l = snprintf(json, sizeof(json), "{\"appareils_modifies\":%d}", n);
        tailhttp_send_json(conn, 200, json, (size_t)l, NULL);
        return;
    }
    tailhttp_send_error(conn, 404, tsc_t("Unknown TailscaleConnect route.", "Route TailscaleConnect inconnue."), "tailscaleconnect", false);
}

/* -------------------------------------------------------------- filtre */

static _Thread_local char appelant[64];      /* de la requête en cours sur ce fil ; vide : ce PC */

bool tsconnect_garde_appelant_coupe(void) { return appelant[0] && tsconnect_garde_lecture_seule(appelant); }

bool tsconnect_garde_requete(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req,
                           bool direct, bool local, bool direct_authentifie) {
    appelant[0] = '\0';
    if (local) {     /* le PC lui-même (panneau, CLI) : clé locale déjà vérifiée par l'hôte */
        if (strncmp(req->path, "/api/tailscaleconnect/", strlen("/api/tailscaleconnect/")) != 0) return false;
        route_locale(host, conn, req);
        return true;
    }
    char ip[64];
    tr_host_get_caller_ip(host, req, direct, ip, sizeof(ip));
    snprintf(appelant, sizeof(appelant), "%s", ip);
    char nom[64] = "", id[64] = "";

    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    /* Page de connexion et jeton du réseau local : gérés par l'hôte, rien d'exposé. */
    if (direct && !direct_authentifie && tsc_garde_reseau_local(G.g)) {
        pthread_mutex_unlock(&G.mu);
        return false;
    }
    if (!direct) identifier(ip, nom, id);
    tsc_appelant_t qui = { .ip = ip, .nom = nom, .id = id, .reseau_local = direct };
    tsc_decision_t d = tsc_garde_examiner(G.g, tr_host_now_ms(), &qui, req->method, req->path);
    sauver_empreintes();
    if (d.verdict == TSC_ATTENDRE) {
        if (d.demander) demander_accord(ip, &d);
        /* Attente de la décision (notification, commande ou widget) ; la garde ferme elle-même une demande dépassée. */
        tsc_etat_t etat;
        while ((etat = tsc_garde_etat(G.g, tr_host_now_ms(), ip)) == TSC_EN_ATTENTE && !G.arret) {
            struct timespec limite;
            clock_gettime(CLOCK_REALTIME, &limite);
            limite.tv_sec += 1;
            pthread_cond_timedwait(&G.cv, &G.mu, &limite);
        }
        if (etat == TSC_ACCORDE) {
            /* L'accord a pu être donné pour regarder seulement : cette requête-ci est jugée avec lui, pas laissée passer d'office. */
            d = tsc_garde_examiner(G.g, tr_host_now_ms(), &qui, req->method, req->path);
        }
        if (etat != TSC_ACCORDE || d.verdict == TSC_ATTENDRE) {
            d.verdict = TSC_REFUSER;
            d.statut = 403;
            d.message = etat == TSC_REFUSE ? tsc_t("Refused on the computer.", "Accès refusé sur le PC.")
                                           : tsc_t("No answer on the computer. Reload the page to ask again.",
                                                   "Pas de réponse sur le PC. Rechargez la page pour redemander.");
        }
    }
    pthread_mutex_unlock(&G.mu);
    if (d.verdict == TSC_LAISSER) return false;
    refuser(conn, req, d.statut, d.message);
    return true;
}

bool tsconnect_garde_refuse_direct(tailhttp_conn_t *conn, const tailhttp_req_t *req) {
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    bool ouvert = tsc_garde_reseau_local(G.g);
    pthread_mutex_unlock(&G.mu);
    if (ouvert) return false;
    refuser(conn, req, 403, tsc_t("Local network access is turned off on this computer.", "L'accès par le réseau local est désactivé sur ce PC."));
    return true;
}

bool tsconnect_garde_lecture_seule(const char *ip) {
    pthread_mutex_lock(&G.mu);
    bool regarder = !G.g || tsc_garde_regarder_seulement(G.g, ip);
    pthread_mutex_unlock(&G.mu);
    return regarder;
}

bool tsconnect_garde_verifier_maj(void) {
    pthread_mutex_lock(&G.mu);
    recharger_si_besoin();
    bool v = tsc_garde_verifier_maj(G.g);
    pthread_mutex_unlock(&G.mu);
    return v;
}

/* ---------------------------------------------------------- cycle de vie */

void tsconnect_garde_demarrer(tr_host_t *host) {
    pthread_mutex_lock(&G.mu);
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", G.chemin_config, sizeof(G.chemin_config));
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", G.chemin_journal, sizeof(G.chemin_journal));
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/empreintes.json", G.chemin_empreintes, sizeof(G.chemin_empreintes));
    recharger_si_besoin();
    charger_empreintes();
    G.host = host;
    G.arret = false;
    journal(NULL, "demarrage", "ce PC", NULL, NULL);
    int n = tsc_garde_nb_appareils(G.g);
    pthread_mutex_unlock(&G.mu);
    if (pthread_create(&G.veilleur, NULL, fil_veilleur, NULL) == 0) G.veilleur_lance = true;
    fprintf(stderr, tsc_t("[tailscaleconnect] guard active: %s (%d allowed device(s))\n",
                          "[tailscaleconnect] garde active : %s (%d appareil(s) autorisé(s))\n"), G.chemin_config, n);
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
    journal(NULL, "arret", "ce PC", NULL, NULL);
    pthread_mutex_unlock(&G.mu);
}

/* ------------------------------------------------------------------ CLI */

static int appel_local(uint16_t port, const char *methode, const char *chemin, const char *corps,
                       char *reponse, size_t cap) {
    char cle[TR_LOCAL_KEY_HEX_LEN + 1] = {0};
    if (!tr_settings_read_local_key(cle, sizeof(cle))) {
        fprintf(stderr, "%s", tsc_t("TailscaleConnect is not running (no local key).\n", "TailscaleConnect ne tourne pas (pas de clé locale).\n"));
        return -1;
    }
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_in adr = { .sin_family = AF_INET, .sin_port = htons(port) };
    adr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&adr, sizeof(adr)) != 0) {
        close(fd);
        fprintf(stderr, tsc_t("TailscaleConnect is not running on port %u.\n", "TailscaleConnect ne tourne pas sur le port %u.\n"), (unsigned)port);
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
    printf(tsc_t("Ask on this computer: %s (accepted for %d min)\n", "Accord sur le PC : %s (valable %d min)\n"),
           tr_jv_bool(tr_jv_get(r, "accord_sur_le_pc"), true) ? tsc_t("yes", "oui") : tsc_t("no", "non"),
           (int)tr_jv_i64(tr_jv_get(r, "duree_accord_min"), 0));
    printf(tsc_t("Local network: %s\n", "Réseau local : %s\n"),
           tr_jv_bool(tr_jv_get(r, "reseau_local"), false) ? tsc_t("open", "autorisé") : tsc_t("closed", "fermé"));
    printf(tsc_t("Open sessions: %d\n", "Sessions en cours : %d\n"), (int)tr_jv_i64(tr_jv_get(r, "sessions"), 0));
    const tr_jv_t *app = tr_jv_get(r, "appareils");
    printf(tsc_t("Allowed devices (%zu):\n", "Appareils autorisés (%zu) :\n"), tr_jv_len(app));
    for (size_t i = 0; i < tr_jv_len(app); ++i) {
        const tr_jv_t *a = tr_jv_at(app, i);
        printf("  - %s%s\n", tr_jv_str(tr_jv_get(a, "nom"), "?"),
               tr_jv_bool(tr_jv_get(a, "controle"), true) ? "" : tsc_t(" (watch only)", " (regarder seulement)"));
        if (tr_jv_bool(tr_jv_get(a, "sans_demander"), false))
            printf("%s", tsc_t("      always accepted, without asking\n", "      toujours accepté, sans demander\n"));
    }
    const tr_jv_t *vus = tr_jv_get(r, "vus");
    if (tr_jv_len(vus) > 0) printf("%s", tsc_t("Devices seen:\n", "Appareils vus :\n"));
    for (size_t i = 0; i < tr_jv_len(vus); ++i) {
        const tr_jv_t *v = tr_jv_at(vus, i);
        printf(tsc_t("  - %s (%s): %s%s%s\n", "  - %s (%s) : %s%s%s\n"),
               tsc_journal_traduit(tr_jv_str(tr_jv_get(v, "nom"), "?")), tr_jv_str(tr_jv_get(v, "ip"), "?"),
               tsc_etat_montre(tr_jv_str(tr_jv_get(v, "etat"), "?")),
               tr_jv_bool(tr_jv_get(v, "autorise"), false) ? "" : tsc_t(", not on the list", ", pas sur la liste"),
               tr_jv_bool(tr_jv_get(v, "connecte"), false) ? tsc_t(", connected", ", connecté") : "");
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
    long duree = 0;
    bool regarder = false, toujours = false, accepter = strcmp(cmd, "accepter") == 0;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            long p = strtol(argv[++i], NULL, 10);
            if (p > 0 && p < 65536) port = (uint16_t)p;
        } else if (accepter && strcmp(argv[i], "--regarder") == 0) {
            regarder = true;
        } else if (accepter && strcmp(argv[i], "--toujours") == 0) {
            toujours = true;
        } else if (accepter && strcmp(argv[i], "--duree") == 0) {
            char *fin = NULL;
            duree = i + 1 < argc ? strtol(argv[++i], &fin, 10) : 0;
            if (!fin || *fin || duree < 1 || duree > 10080) {
                fprintf(stderr, "%s", tsc_t("--minutes: a number of minutes, from 1 to 10080 (7 days).\n",
                                            "--duree : un nombre de minutes, de 1 à 10080 (7 jours).\n"));
                return 2;
            }
        } else if (argv[i][0] == '-' && strcmp(argv[i], "--json") != 0) {
            fprintf(stderr, tsc_t("Unknown option: %s\n", "Option inconnue : %s\n"), argv[i]);      /* ne pas accorder plus que demandé */
            return 2;
        } else if (!nom && strcmp(argv[i], "--json") != 0) {
            nom = argv[i];
        }
    }
    if (toujours && (duree || regarder)) {
        fprintf(stderr, "%s", tsc_t("--always cannot be combined with --minutes or --watch.\n", "--toujours ne va pas avec --duree ni --regarder.\n"));
        return 2;
    }
    char reponse[65536];
    int statut;
    if (strcmp(cmd, "couper") == 0) {
        statut = appel_local(port, "POST", "/api/tailscaleconnect/couper", "{}", reponse, sizeof(reponse));
        if (statut != 200) return 1;
        tr_jv_t *r = tr_json_parse(reponse, strlen(reponse));
        printf(tsc_t("Everyone is disconnected: %d session(s) closed. Current approvals are withdrawn.\n",
                     "Tout est coupé : %d session(s) fermée(s). Les accords en cours sont retirés.\n"),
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
        fprintf(stderr, tsc_t("Usage: %s %s <device-name>%s\n", "Usage : %s %s <nom-de-l-appareil>%s\n"), argv[0], tsc_commande_montree(cmd),
                accepter ? tsc_t(" [--minutes N] [--watch] | --always", " [--duree minutes] [--regarder] | --toujours") : "");
        return 2;
    }
    char corps[224];
    snprintf(corps, sizeof(corps), "{\"appareil\":\"%s\",\"decision\":\"%s\",\"duree_min\":%ld,\"regarder\":%s}", nom, cmd, duree, regarder ? "true" : "false");
    statut = appel_local(port, "POST", "/api/tailscaleconnect/decision", corps, reponse, sizeof(reponse));
    if (statut != 200) return 1;
    tr_jv_t *r = tr_json_parse(reponse, strlen(reponse));
    int n = (int)tr_jv_i64(tr_jv_get(r, "appareils_modifies"), 0);
    tr_json_free(r);
    if (n == 0) {
        printf(tsc_t("No pending request from “%s”.\n", "Aucune demande en cours pour « %s ».\n"), nom);
        return 1;
    }
    printf(accepter ? tsc_t("%s: access granted", "%s : accès accordé") : tsc_t("%s: access refused", "%s : accès refusé"), nom);
    if (duree) printf(tsc_t(" for %ld min", " pour %ld min"), duree);
    puts(regarder ? tsc_t(", to watch only.", ", pour regarder seulement.") : ".");
    /* L'accord d'abord : « toujours » ne s'écrit que pour un appareil qui demande vraiment, là, maintenant. */
    return toujours ? tsconnect_changer_liste(argv[0], nom, "toujours") : 0;
}
