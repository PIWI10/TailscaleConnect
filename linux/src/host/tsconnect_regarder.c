#include "tsconnect_regarder.h"
#include "tsc_langue.h"

#include "tr_json.h"
#include "tsconnect_appareils.h"
#include "tsconnect_regarder_js.h"      /* généré par CMake à partir de tsconnect_regarder.js */

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define MESSAGE_MAX (4u << 20)

/* ------------------------------------------------------------------ adresse */

bool tsconnect_regarder_url_valide(const char *url) {
    static const char debut[] = "https://", fin[] = ":7443";
    if (!url || strncmp(url, debut, sizeof(debut) - 1) != 0) return false;
    const char *nom = url + sizeof(debut) - 1;
    size_t n = strspn(nom, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-");
    return n > 0 && n <= 253 && strcmp(nom + n, fin) == 0;
}

static bool premiere_partie(const char *dns, const char *quoi) {
    size_t n = strcspn(dns, ".");
    return n > 0 && strlen(quoi) == n && strncasecmp(dns, quoi, n) == 0;
}

/* Même nom, aux espaces près : macOS met des espaces insécables dans « Mac mini de … », que personne ne tape. */
static bool meme_nom(const char *a, const char *b) {
    for (;;) {
        bool ea = false, eb = false;
        while (*a == ' ' || strncmp(a, "\xc2\xa0", 2) == 0) { a += *a == ' ' ? 1 : 2; ea = true; }
        while (*b == ' ' || strncmp(b, "\xc2\xa0", 2) == 0) { b += *b == ' ' ? 1 : 2; eb = true; }
        if (ea != eb || strncasecmp(a, b, 1) != 0) return false;
        if (!*a) return true;
        ++a;
        ++b;
    }
}

bool tsconnect_regarder_trouver(const tr_ts_status_t *st, const char *quoi, char *url, size_t cap) {
    if (!st || !quoi || !quoi[0]) return false;
    const tr_ts_peer_t *trouve = NULL;
    for (size_t i = 0; i < st->peer_count && i < TR_TS_MAX_PEERS; ++i) {
        const tr_ts_peer_t *p = &st->peers[i];
        if (!p->online || !p->dns[0] || !tsconnect_est_ordinateur(p->os)) continue;
        if (!meme_nom(p->hostname, quoi) && strcasecmp(p->dns, quoi) != 0 && strcmp(p->ipv4, quoi) != 0 &&
            !premiere_partie(p->dns, quoi)) continue;
        if (trouve) return false;
        trouve = p;
    }
    if (!trouve) return false;
    int n = snprintf(url, cap, "https://%s:%u", trouve->dns, (unsigned)TR_TS_DEFAULT_HTTPS_PORT);
    return n > 0 && (size_t)n < cap && tsconnect_regarder_url_valide(url);
}

/* ------------------------------------------------- dialogue avec le navigateur */

typedef struct { char *t; size_t n; bool echec; } suite_t;

static void ajouter(suite_t *s, tr_jb_t *jb) {
    tr_jb_obj_end(jb);
    size_t n = 0;
    char *m = tr_jb_take(jb, &n);
    char *t = m && !s->echec ? realloc(s->t, s->n + n + 1) : NULL;
    if (t) {
        memcpy(t + s->n, m, n + 1);
        s->t = t;
        s->n += n + 1;
    } else s->echec = true;
    free(m);
}

static tr_jb_t commande(const char *methode, const char *session) {
    static int64_t id;
    tr_jb_t jb;
    tr_jb_init(&jb, 512);
    tr_jb_obj_begin(&jb);
    tr_jb_kv_int(&jb, "id", ++id);
    tr_jb_kv_str(&jb, "method", methode);
    if (session) tr_jb_kv_str(&jb, "sessionId", session);
    tr_jb_kv_obj_begin(&jb, "params");
    return jb;
}

static void finir(suite_t *s, tr_jb_t *jb) {
    tr_jb_obj_end(jb);
    ajouter(s, jb);
}

/* Toute nouvelle page est arrêtée par le navigateur avant de charger quoi que ce soit : le script y est posé, puis elle
 * repart. Une fenêtre ouverte à la main depuis celle-ci est donc muette elle aussi. */
static void attacher_tout(suite_t *s, const char *session) {
    tr_jb_t jb = commande("Target.setAutoAttach", session);
    tr_jb_kv_bool(&jb, "autoAttach", true);
    tr_jb_kv_bool(&jb, "waitForDebuggerOnStart", true);
    tr_jb_kv_bool(&jb, "flatten", true);
    finir(s, &jb);
}

char *tsconnect_regarder_repondre(const char *message, const char *url, bool *page_ouverte, size_t *n) {
    suite_t s = { 0 };
    tr_jb_t jb;
    *n = 0;
    if (!message) {          /* premier mot */
        attacher_tout(&s, NULL);
    } else {
        tr_jv_t *m = tr_json_parse(message, strlen(message));
        const tr_jv_t *p = tr_jv_get(m, "params");
        const char *methode = tr_jv_str(tr_jv_get(m, "method"), "");
        const char *session = tr_jv_str(tr_jv_get(p, "sessionId"), "");
        if (strcmp(methode, "Target.attachedToTarget") == 0 && session[0]) {
            const char *type = tr_jv_str(tr_jv_get(tr_jv_get(p, "targetInfo"), "type"), "");
            if (strcmp(type, "page") == 0 || strcmp(type, "iframe") == 0) {
                jb = commande("Page.enable", session);
                finir(&s, &jb);
                jb = commande("Page.addScriptToEvaluateOnNewDocument", session);
                tr_jb_kv_str(&jb, "source", TSCONNECT_REGARDER_JS);
                finir(&s, &jb);
                if (strcmp(type, "page") == 0 && !*page_ouverte) {
                    *page_ouverte = true;
                    jb = commande("Page.navigate", session);
                    tr_jb_kv_str(&jb, "url", url);
                    finir(&s, &jb);
                }
            }
            jb = commande("Runtime.runIfWaitingForDebugger", session);
            finir(&s, &jb);
        }
        tr_json_free(m);
    }
    if (s.echec) {
        free(s.t);
        return NULL;
    }
    *n = s.n;
    return s.t;
}

static bool ecrire(int fd, const char *t, size_t n) {
    while (n > 0) {
        ssize_t e = write(fd, t, n);
        if (e < 0 && errno == EINTR) continue;
        if (e <= 0) return false;
        t += e;
        n -= (size_t)e;
    }
    return true;
}

static volatile sig_atomic_t arret;
static void sur_signal(int s) { (void)s; arret = 1; }

/* Jusqu'à la fermeture de la fenêtre. Faux si la page n'a jamais pu s'ouvrir. */
static bool dialoguer(int entree, int sortie, const char *url) {
    bool ouverte = false;
    size_t n = 0, plein = 0, cap = 65536;
    char *tampon = malloc(cap), *r = tsconnect_regarder_repondre(NULL, url, &ouverte, &n);
    bool ok = tampon && r && ecrire(sortie, r, n);
    free(r);
    while (ok && !arret) {
        if (plein == cap) {
            char *plus = cap < MESSAGE_MAX ? realloc(tampon, cap * 2) : NULL;
            if (!plus) break;
            tampon = plus;
            cap *= 2;
        }
        ssize_t lu = read(entree, tampon + plein, cap - plein);
        if (lu < 0 && errno == EINTR) continue;
        if (lu <= 0) break;
        plein += (size_t)lu;
        char *debut = tampon, *zero;
        while (ok && (zero = memchr(debut, '\0', plein - (size_t)(debut - tampon)))) {
            r = tsconnect_regarder_repondre(debut, url, &ouverte, &n);
            if (r) ok = ecrire(sortie, r, n);
            free(r);
            debut = zero + 1;
        }
        plein -= (size_t)(debut - tampon);
        memmove(tampon, debut, plein);
    }
    free(tampon);
    return ouverte;
}

/* ---------------------------------------------------------------- navigateur */

static bool dans_le_path(const char *nom, char *out, size_t cap) {
    if (strchr(nom, '/')) return snprintf(out, cap, "%s", nom) < (int)cap && access(out, X_OK) == 0;
    const char *p = getenv("PATH");
    while (p && *p) {
        size_t l = strcspn(p, ":");
        if (l > 0 && snprintf(out, cap, "%.*s/%s", (int)l, p, nom) < (int)cap && access(out, X_OK) == 0) return true;
        p += l;
        if (*p == ':') ++p;
    }
    return false;
}

static bool trouver_navigateur(char *out, size_t cap) {
    static const char *const NOMS[] = { "chromium", "google-chrome-stable", "google-chrome", "chromium-browser",
                                        "brave", "brave-browser", "microsoft-edge-stable", "vivaldi-stable" };
    const char *choisi = getenv("TSCONNECT_NAVIGATEUR");
    if (choisi && choisi[0]) return dans_le_path(choisi, out, cap);
    for (size_t i = 0; i < sizeof(NOMS) / sizeof(NOMS[0]); ++i) if (dans_le_path(NOMS[i], out, cap)) return true;
    return false;
}

static int effacer(const char *chemin, const struct stat *st, int type, struct FTW *ftw) {
    (void)st; (void)type; (void)ftw;
    return remove(chemin), 0;
}

/* Sans terminal (bouton du widget), le message passe par une notification. */
static int echec(const char *message) {
    fprintf(stderr, "%s\n", message);
#ifdef TSCONNECT_BANC_ESSAI
    const bool silence = getenv("TSCONNECT_BANC_SILENCE") != NULL;
#else
    const bool silence = false;
#endif
    if (!isatty(STDERR_FILENO) && !silence) {
        pid_t p = fork();
        if (p == 0) {
            execlp("notify-send", "notify-send", "-a", "TailscaleConnect", "TailscaleConnect", message, (char *)NULL);
            _exit(127);
        }
        if (p > 0) waitpid(p, NULL, 0);
    }
    return 1;
}

static int regarder(const char *url) {
    char navigateur[512];
    if (!trouver_navigateur(navigateur, sizeof(navigateur)))
        return echec(tsc_t("Watching a computer needs Chromium, Chrome, Brave, Edge or Vivaldi.",
                           "Pour regarder un ordinateur, il faut Chromium, Chrome, Brave, Edge ou Vivaldi."));
    const char *base = getenv("XDG_RUNTIME_DIR");
    char profil[512], arg_profil[560];
    if (snprintf(profil, sizeof(profil), "%s/tailscaleconnect-regarder-XXXXXX", base && base[0] == '/' ? base : "/tmp") >= (int)sizeof(profil) ||
        !mkdtemp(profil)) return echec(tsc_t("The window could not be prepared.", "Impossible de préparer la fenêtre."));
    snprintf(arg_profil, sizeof(arg_profil), "--user-data-dir=%s", profil);

    /* Le navigateur lit ses ordres sur 3 et répond sur 4 : un tube, pas un port que d'autres programmes pourraient ouvrir. */
    int vers[2] = { -1, -1 }, de[2] = { -1, -1 };
    bool ouverte = false;
    pid_t enfant = pipe2(vers, O_CLOEXEC) == 0 && pipe2(de, O_CLOEXEC) == 0 ? fork() : -1;
    if (enfant == 0) {
        int lire = fcntl(vers[0], F_DUPFD, 10), ecrit = fcntl(de[1], F_DUPFD, 10);
        if (lire < 0 || ecrit < 0 || dup2(lire, 3) < 0 || dup2(ecrit, 4) < 0) _exit(127);
        close(lire);
        close(ecrit);
        execl(navigateur, navigateur, "--remote-debugging-pipe", arg_profil, "--no-first-run", "--no-default-browser-check",
              "--disable-sync", "--autoplay-policy=no-user-gesture-required", "--app=data:text/html,TailscaleConnect", (char *)NULL);
        _exit(127);
    }
    if (vers[0] >= 0) close(vers[0]);
    if (de[1] >= 0) close(de[1]);
    if (enfant > 0) {
        struct sigaction sa = { .sa_handler = sur_signal };
        sigaction(SIGINT, &sa, NULL);
        sigaction(SIGTERM, &sa, NULL);
        sigaction(SIGHUP, &sa, NULL);
        signal(SIGPIPE, SIG_IGN);
        ouverte = dialoguer(de[0], vers[1], url);
    }
    if (vers[1] >= 0) close(vers[1]);      /* le navigateur se ferme quand son tube se ferme */
    if (de[0] >= 0) close(de[0]);
    if (enfant > 0) {
        for (int i = 0; i < 50 && waitpid(enfant, NULL, WNOHANG) == 0; ++i) {
            if (i == 30) kill(enfant, SIGTERM);
            usleep(100000);
        }
    }
    nftw(profil, effacer, 16, FTW_DEPTH | FTW_PHYS);
    return ouverte || arret ? 0 : echec(tsc_t("The browser could not open the window.", "Le navigateur n'a pas pu ouvrir la fenêtre."));
}

int tsconnect_regarder_cli(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "regarder") != 0) return -1;
    if (argc != 3 || argv[2][0] == '-') {
        fprintf(stderr, tsc_t("Usage: %s watch <computer>\n"
                              "Shows its screen live, without touching anything or disconnecting whoever is using it.\n",
                              "Usage : %s regarder <ordinateur>\n"
                              "Montre son écran en direct, sans rien y toucher ni couper celui qui s'en sert.\n"), argv[0]);
        return 2;
    }
#ifdef TSCONNECT_BANC_ESSAI
    if (strncmp(argv[2], "http://127.0.0.1:", 17) == 0) return regarder(argv[2]);
#endif
    if (tsconnect_regarder_url_valide(argv[2])) return regarder(argv[2]);
    static tr_ts_status_t st;   /* gros (64 pairs) : hors de la pile */
    if (tr_tailscale_query(&st, TR_TS_DEFAULT_HTTPS_PORT) != 0 || !st.running) return echec(tsc_t("Tailscale is not connected.", "Tailscale n'est pas connecté."));
    char url[300];
    if (!tsconnect_regarder_trouver(&st, argv[2], url, sizeof(url)))
        return echec(tsc_t("Computer not found or offline. For the names: tailscaleconnect computers",
                           "Ordinateur introuvable ou hors ligne. Les noms : tailscaleconnect appareils"));
    return regarder(url);
}
