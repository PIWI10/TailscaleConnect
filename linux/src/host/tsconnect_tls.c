#include "tsconnect_tls.h"
#include "tsc_langue.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_CONNEXIONS   128
#define MAX_PAR_ADRESSE  32
#define TAMPON           32768
#define POIGNEE_MS       10000      /* délai de la poignée de main TLS */
#define INACTIF_MS       900000     /* connexion sans un octet : fermée après 15 min */
#define TOUR_MS          2000       /* surveillance de l'interface et du certificat */

typedef struct {
    bool utilise;
    uint16_t port_local;            /* port source de la connexion vers 127.0.0.1 (0 : pas encore ouverte) */
    char ip[64];
} passage_t;

typedef struct {
    int fd;
    unsigned interface;
    char ip[64];
} ecoute_t;

static struct {
    pthread_mutex_t mu;
    bool actif;
    bool arret;
    pthread_t fil;
    tsconnect_tls_cfg_t cfg;
    SSL_CTX *ctx;
    struct timespec mtime_cert, mtime_cle;
    ecoute_t ecoutes[TSCONNECT_TLS_IPS];
    uint16_t port;
    passage_t passages[MAX_CONNEXIONS];
    int n_connexions;
} R = { .mu = PTHREAD_MUTEX_INITIALIZER, .ecoutes = { { .fd = -1 }, { .fd = -1 } } };

typedef struct {
    int fd;
    int place;
    SSL *ssl;
} connexion_t;

static int64_t maintenant_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool en_arret(void) {
    pthread_mutex_lock(&R.mu);
    bool a = R.arret;
    pthread_mutex_unlock(&R.mu);
    return a;
}

/* ---------------------------------------------------------- certificat */

static int choisir_alpn(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                        const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl;
    (void)arg;
    static const unsigned char http11[] = "\x08http/1.1";
    unsigned char *choix = NULL;
    if (SSL_select_next_proto(&choix, outlen, http11, sizeof(http11) - 1, in, inlen) != OPENSSL_NPN_NEGOTIATED) {
        return SSL_TLSEXT_ERR_NOACK;
    }
    *out = choix;
    return SSL_TLSEXT_ERR_OK;
}

static size_t longueur_asn1(const ASN1_STRING *a) {
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
    return (size_t)ASN1_STRING_get_length(a);
#else
    return (size_t)ASN1_STRING_length(a);
#endif
}

/* X509_check_host et X509_cmp_current_time sont dépréciées depuis OpenSSL 4, leurs remplaçantes absentes de la 3. */
static bool certificat_couvre(X509 *x, const char *nom) {
    GENERAL_NAMES *noms = X509_get_ext_d2i(x, NID_subject_alt_name, NULL, NULL);
    const char *point = strchr(nom, '.');
    bool couvert = false;
    for (int i = 0; noms && !couvert && i < sk_GENERAL_NAME_num(noms); ++i) {
        const GENERAL_NAME *g = sk_GENERAL_NAME_value(noms, i);
        if (g->type != GEN_DNS) continue;
        const char *d = (const char *)ASN1_STRING_get0_data(g->d.dNSName);
        size_t l = longueur_asn1(g->d.dNSName);
        if (!d || l == 0 || memchr(d, '\0', l)) continue;
        if (l == strlen(nom) && strncasecmp(d, nom, l) == 0) couvert = true;
        /* « *.domaine » couvre exactement une étiquette. */
        else if (l > 2 && d[0] == '*' && point && l - 1 == strlen(point) && strncasecmp(d + 1, point, l - 1) == 0) couvert = true;
    }
    GENERAL_NAMES_free(noms);
    return couvert;
}

static bool certificat_expire(X509 *x) {
    struct tm fin;
    memset(&fin, 0, sizeof(fin));
    if (ASN1_TIME_to_tm(X509_get0_notAfter(x), &fin) != 1) return true;
    return timegm(&fin) <= time(NULL);
}

static SSL_CTX *charger_certificat(const tsconnect_tls_cfg_t *cfg, struct timespec *mc, struct timespec *mk,
                                   char *err, size_t cap) {
    struct stat sc, sk;
    if (stat(cfg->certificat, &sc) != 0) {
        snprintf(err, cap, tsc_t("certificate not found: %s", "certificat introuvable : %s"), cfg->certificat);
        return NULL;
    }
    if (stat(cfg->cle, &sk) != 0) {
        snprintf(err, cap, tsc_t("certificate key not found: %s", "clé du certificat introuvable : %s"), cfg->cle);
        return NULL;
    }
    if (sk.st_mode & 077) {
        snprintf(err, cap, tsc_t("certificate key readable by other users (chmod 600 %s)", "clé du certificat lisible par d'autres utilisateurs (chmod 600 %s)"), cfg->cle);
        return NULL;
    }
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx) {
        snprintf(err, cap, "%s", tsc_t("OpenSSL unavailable", "OpenSSL indisponible"));
        return NULL;
    }
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    SSL_CTX_set_options(ctx, SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_COMPRESSION);
    SSL_CTX_set_mode(ctx, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
    SSL_CTX_set_alpn_select_cb(ctx, choisir_alpn, NULL);
    const char *probleme = NULL;
    if (SSL_CTX_use_certificate_chain_file(ctx, cfg->certificat) != 1) probleme = tsc_t("the certificate cannot be read", "certificat illisible");
    else if (SSL_CTX_use_PrivateKey_file(ctx, cfg->cle, SSL_FILETYPE_PEM) != 1 ||
             SSL_CTX_check_private_key(ctx) != 1) probleme = tsc_t("the key does not match the certificate", "la clé ne correspond pas au certificat");
    else {
        X509 *x = SSL_CTX_get0_certificate(ctx);
        if (!x || !certificat_couvre(x, cfg->nom)) {
            snprintf(err, cap, tsc_t("the certificate does not cover %s", "le certificat ne couvre pas %s"), cfg->nom);
            SSL_CTX_free(ctx);
            ERR_clear_error();
            return NULL;
        }
        if (certificat_expire(x)) probleme = tsc_t("the certificate has expired", "certificat expiré");
    }
    ERR_clear_error();
    if (probleme) {
        snprintf(err, cap, "%s", probleme);
        SSL_CTX_free(ctx);
        return NULL;
    }
    *mc = sc.st_mtim;
    *mk = sk.st_mtim;
    return ctx;
}

static bool meme_date(const struct timespec *a, const struct timespec *b) {
    return a->tv_sec == b->tv_sec && a->tv_nsec == b->tv_nsec;
}

/* Certificat renouvelé sur le disque : repris sans relancer l'hôte. En cas de souci, l'ancien reste. */
static void reprendre_certificat(void) {
    struct stat sc, sk;
    if (stat(R.cfg.certificat, &sc) != 0 || stat(R.cfg.cle, &sk) != 0) return;
    if (meme_date(&sc.st_mtim, &R.mtime_cert) && meme_date(&sk.st_mtim, &R.mtime_cle)) return;
    char err[256];
    struct timespec mc, mk;
    SSL_CTX *neuf = charger_certificat(&R.cfg, &mc, &mk, err, sizeof(err));
    R.mtime_cert = sc.st_mtim;      /* un fichier fautif n'est signalé qu'une fois */
    R.mtime_cle = sk.st_mtim;
    if (!neuf) {
        fprintf(stderr, tsc_t("[tailscaleconnect] new certificate refused, the old one stays: %s\n", "[tailscaleconnect] nouveau certificat refusé, l'ancien reste : %s\n"), err);
        return;
    }
    pthread_mutex_lock(&R.mu);
    SSL_CTX *vieux = R.ctx;
    R.ctx = neuf;
    pthread_mutex_unlock(&R.mu);
    SSL_CTX_free(vieux);            /* les connexions en cours en gardent leur propre référence */
    fprintf(stderr, "%s", tsc_t("[tailscaleconnect] renewed certificate loaded\n", "[tailscaleconnect] certificat renouvelé repris\n"));
}

/* ------------------------------------------------------------- adresses */

static bool adresse_du_tailnet(const char *ip) {
#ifdef TSCONNECT_TLS_ESSAI
    return ip[0] != '\0';           /* test unitaire : tout se passe sur 127.0.0.1 */
#else
    struct in_addr v4;
    if (inet_pton(AF_INET, ip, &v4) == 1) return (ntohl(v4.s_addr) & 0xFFC00000u) == 0x64400000u;
    static const uint8_t prefixe[6] = { 0xfd, 0x7a, 0x11, 0x5c, 0xa1, 0xe0 };
    struct in6_addr v6;
    return inet_pton(AF_INET6, ip, &v6) == 1 && memcmp(v6.s6_addr, prefixe, sizeof(prefixe)) == 0;
#endif
}

/* Interface qui porte cette adresse : 0 si aucune. */
static unsigned interface_de(const char *ip, char nom[IF_NAMESIZE]) {
    struct ifaddrs *liste = NULL;
    unsigned index = 0;
    if (getifaddrs(&liste) != 0) return 0;
    for (struct ifaddrs *i = liste; i && !index; i = i->ifa_next) {
        if (!i->ifa_addr) continue;
        char texte[64] = "";
        if (i->ifa_addr->sa_family == AF_INET) {
            inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr, texte, sizeof(texte));
        } else if (i->ifa_addr->sa_family == AF_INET6) {
            inet_ntop(AF_INET6, &((struct sockaddr_in6 *)(void *)i->ifa_addr)->sin6_addr, texte, sizeof(texte));
        }
        if (strcmp(texte, ip) == 0) {
            index = if_nametoindex(i->ifa_name);
            snprintf(nom, IF_NAMESIZE, "%s", i->ifa_name);
        }
    }
    freeifaddrs(liste);
    return index;
}

static int ouvrir_ecoute(const char *ip, uint16_t port, const char *interface) {
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof(ss));
    socklen_t len;
    struct sockaddr_in *s4 = (struct sockaddr_in *)&ss;
    struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)&ss;
    if (inet_pton(AF_INET, ip, &s4->sin_addr) == 1) {
        s4->sin_family = AF_INET;
        s4->sin_port = htons(port);
        len = sizeof(*s4);
    } else {
        memset(&ss, 0, sizeof(ss));
        if (inet_pton(AF_INET6, ip, &s6->sin6_addr) != 1) return -1;
        s6->sin6_family = AF_INET6;
        s6->sin6_port = htons(port);
        len = sizeof(*s6);
    }
    int fd = socket(ss.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    int un = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &un, sizeof(un));
    if (ss.ss_family == AF_INET6) setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &un, sizeof(un));
    /* Lier l'adresse ne suffit pas : Linux accepte pour elle des paquets arrivés par le Wi-Fi ou l'Ethernet. */
    if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, interface, (socklen_t)strlen(interface) + 1) != 0 ||
        bind(fd, (struct sockaddr *)&ss, len) != 0 || listen(fd, 32) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

/* Ouvre ce qui manque, referme ce qui a disparu (tailscaled relancé, adresse changée). Renvoie le nombre
 * d'écoutes ouvertes. Seul le fil d'écoute l'appelle, ou le démarrage avant de le lancer. */
static int entretenir_ecoutes(char *err, size_t cap) {
    int ouvertes = 0;
    for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) {
        ecoute_t *e = &R.ecoutes[i];
        char nom[IF_NAMESIZE] = "";
        unsigned index = e->ip[0] ? interface_de(e->ip, nom) : 0;
        if (e->fd >= 0 && index != e->interface) {
            close(e->fd);
            e->fd = -1;
        }
        if (e->fd < 0 && index) {
            e->fd = ouvrir_ecoute(e->ip, R.port, nom);
            e->interface = index;
            if (e->fd < 0 && err) snprintf(err, cap, tsc_t("cannot listen on %s:%u: %s", "écoute impossible sur %s:%u : %s"), e->ip, (unsigned)R.port, strerror(errno));
            if (e->fd >= 0 && R.port == 0) {
                struct sockaddr_in s;
                socklen_t l = sizeof(s);
                if (getsockname(e->fd, (struct sockaddr *)&s, &l) == 0) R.port = ntohs(s.sin_port);
            }
        }
        if (e->fd >= 0) ouvertes++;
    }
    return ouvertes;
}

static bool relire_adresses(void) {
    char ips[TSCONNECT_TLS_IPS][64];
    memset(ips, 0, sizeof(ips));
    int n = R.cfg.adresses ? R.cfg.adresses(ips) : 0;
    if (n <= 0) return false;
    for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) {
        ips[i][sizeof(ips[i]) - 1] = '\0';
        const char *ip = i < n && adresse_du_tailnet(ips[i]) ? ips[i] : "";
        if (strcmp(R.ecoutes[i].ip, ip) == 0) continue;
        if (R.ecoutes[i].fd >= 0) close(R.ecoutes[i].fd);
        R.ecoutes[i].fd = -1;
        snprintf(R.ecoutes[i].ip, sizeof(R.ecoutes[i].ip), "%.63s", ip);
    }
    return true;
}

/* ------------------------------------------------------------ passages */

static int prendre_place(const char *ip) {
    int libre = -1, de_cette_adresse = 0;
    pthread_mutex_lock(&R.mu);
    for (int i = 0; i < MAX_CONNEXIONS; ++i) {
        if (!R.passages[i].utilise) {
            if (libre < 0) libre = i;
        } else if (strcmp(R.passages[i].ip, ip) == 0) {
            de_cette_adresse++;
        }
    }
    if (de_cette_adresse >= MAX_PAR_ADRESSE) libre = -1;
    if (libre >= 0) {
        R.passages[libre].utilise = true;
        R.passages[libre].port_local = 0;
        snprintf(R.passages[libre].ip, sizeof(R.passages[libre].ip), "%s", ip);
        R.n_connexions++;
    }
    pthread_mutex_unlock(&R.mu);
    return libre;
}

static void rendre_place(int place) {
    pthread_mutex_lock(&R.mu);
    R.passages[place].utilise = false;
    R.passages[place].port_local = 0;
    R.n_connexions--;
    pthread_mutex_unlock(&R.mu);
}

static bool chercher_appelant(const char *peer_ip, uint16_t peer_port, char *out, size_t cap) {
    if (!peer_ip || strcmp(peer_ip, "127.0.0.1") != 0 || peer_port == 0) return false;
    bool trouve = false;
    pthread_mutex_lock(&R.mu);
    for (int i = 0; i < MAX_CONNEXIONS && !trouve; ++i) {
        if (!R.passages[i].utilise || R.passages[i].port_local != peer_port) continue;
        if (out && cap) snprintf(out, cap, "%s", R.passages[i].ip);
        trouve = true;
    }
    pthread_mutex_unlock(&R.mu);
    return trouve;
}

/* L'appelant est résolu une seule fois, à l'arrivée de la requête : s'il ferme sa connexion pendant qu'on la traite, le relais l'oublie,
 * et la requête ne doit pas se mettre à croire l'adresse écrite dans ses en-têtes. */
static _Thread_local struct {
    char ip[64];
    uint16_t port;
    bool connu, par_relais;
    char appelant[64];
} requete;

void tsconnect_tls_requete(const char *peer_ip, uint16_t peer_port) {
    snprintf(requete.ip, sizeof(requete.ip), "%s", peer_ip ? peer_ip : "");
    requete.port = peer_port;
    requete.appelant[0] = '\0';
    requete.par_relais = chercher_appelant(peer_ip, peer_port, requete.appelant, sizeof(requete.appelant));
    requete.connu = true;
}

bool tsconnect_tls_appelant(const char *peer_ip, uint16_t peer_port, char *out, size_t cap) {
    if (!requete.connu || !peer_ip || requete.port != peer_port || strcmp(requete.ip, peer_ip) != 0) return chercher_appelant(peer_ip, peer_port, out, cap);
    if (requete.par_relais && out && cap) snprintf(out, cap, "%s", requete.appelant);
    return requete.par_relais;
}

/* Connexion vers le serveur local. Le port source est noté avant connect() : l'hôte ne peut pas recevoir une
 * requête dont il ne connaîtrait pas encore l'appelant. */
static int joindre_hote(int place) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_in s;
    memset(&s, 0, sizeof(s));
    s.sin_family = AF_INET;
    s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t l = sizeof(s);
    if (bind(fd, (struct sockaddr *)&s, sizeof(s)) != 0 || getsockname(fd, (struct sockaddr *)&s, &l) != 0) {
        close(fd);
        return -1;
    }
    pthread_mutex_lock(&R.mu);
    R.passages[place].port_local = ntohs(s.sin_port);
    pthread_mutex_unlock(&R.mu);
    s.sin_port = htons(R.cfg.port_local);
    if (connect(fd, (struct sockaddr *)&s, sizeof(s)) != 0) {
        close(fd);
        return -1;
    }
    int un = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &un, sizeof(un));
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    return fd;
}

/* ----------------------------------------------------------- transport */

static bool poignee(SSL *ssl, int fd) {
    int64_t limite = maintenant_ms() + POIGNEE_MS;
    for (;;) {
        ERR_clear_error();
        int r = SSL_accept(ssl);
        if (r == 1) return true;
        int e = SSL_get_error(ssl, r);
        if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) return false;
        int64_t reste = limite - maintenant_ms();
        if (reste <= 0 || en_arret()) return false;
        struct pollfd p = { .fd = fd, .events = e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT };
        if (poll(&p, 1, reste < 500 ? (int)reste : 500) < 0 && errno != EINTR) return false;
    }
}

typedef struct {
    unsigned char o[TAMPON];
    size_t debut, fin;
} tampon_t;

static bool vide(const tampon_t *t) { return t->debut == t->fin; }

/* Recopie les octets dans les deux sens jusqu'à la fin d'un des deux côtés. */
static void relayer(SSL *ssl, int fd_tls, int fd_hote) {
    tampon_t *monte = malloc(sizeof(tampon_t));      /* appelant → hôte */
    tampon_t *descend = malloc(sizeof(tampon_t));    /* hôte → appelant */
    if (!monte || !descend) goto fin;
    monte->debut = monte->fin = descend->debut = descend->fin = 0;
    bool fin_tls = false, fin_hote = false;
    int64_t dernier = maintenant_ms();
    for (;;) {
        bool avance = false;
        short veut_tls = 0;
        if (vide(monte) && !fin_tls) {
            ERR_clear_error();
            int r = SSL_read(ssl, monte->o, sizeof(monte->o));
            if (r > 0) {
                monte->debut = 0;
                monte->fin = (size_t)r;
                avance = true;
            } else {
                int e = SSL_get_error(ssl, r);
                if (e == SSL_ERROR_WANT_READ) veut_tls |= POLLIN;
                else if (e == SSL_ERROR_WANT_WRITE) veut_tls |= POLLOUT;
                else fin_tls = true;
            }
        }
        if (!vide(monte)) {
            ssize_t r = send(fd_hote, monte->o + monte->debut, monte->fin - monte->debut, MSG_NOSIGNAL);
            if (r > 0) {
                monte->debut += (size_t)r;
                avance = true;
            } else if (r < 0 && errno != EAGAIN && errno != EINTR) {
                monte->debut = monte->fin = 0;       /* l'hôte ne lit plus : finir d'envoyer sa réponse */
                fin_tls = true;
            }
        }
        if (vide(descend) && !fin_hote) {
            ssize_t r = recv(fd_hote, descend->o, sizeof(descend->o), 0);
            if (r > 0) {
                descend->debut = 0;
                descend->fin = (size_t)r;
                avance = true;
            } else if (r == 0 || (errno != EAGAIN && errno != EINTR)) {
                fin_hote = true;
            }
        }
        if (!vide(descend)) {
            ERR_clear_error();
            int r = SSL_write(ssl, descend->o + descend->debut, (int)(descend->fin - descend->debut));
            if (r > 0) {
                descend->debut += (size_t)r;
                avance = true;
            } else {
                int e = SSL_get_error(ssl, r);
                if (e == SSL_ERROR_WANT_WRITE) veut_tls |= POLLOUT;
                else if (e == SSL_ERROR_WANT_READ) veut_tls |= POLLIN;
                else break;                          /* l'appelant est parti */
            }
        }
        if (fin_hote && vide(descend)) {
            SSL_shutdown(ssl);
            break;
        }
        if (fin_tls && vide(monte)) break;
        if (avance) {
            dernier = maintenant_ms();
            continue;
        }
        if (en_arret() || maintenant_ms() - dernier > INACTIF_MS) break;
        /* Rien à attendre d'un côté : fd -1, sinon POLLHUP y reviendrait en boucle. */
        short veut_hote = (short)((vide(descend) && !fin_hote ? POLLIN : 0) | (vide(monte) ? 0 : POLLOUT));
        struct pollfd p[2] = {
            { .fd = veut_tls ? fd_tls : -1, .events = veut_tls },
            { .fd = veut_hote ? fd_hote : -1, .events = veut_hote },
        };
        if (poll(p, 2, 1000) < 0 && errno != EINTR) break;
        if ((p[0].revents & (POLLERR | POLLNVAL)) || (p[1].revents & POLLNVAL)) break;
    }
fin:
    free(monte);
    free(descend);
}

static void *fil_connexion(void *arg) {
    connexion_t *c = arg;
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGPIPE);                          /* SSL_write vers un appelant parti */
    pthread_sigmask(SIG_BLOCK, &s, NULL);
    int hote = -1;
    if (poignee(c->ssl, c->fd) && (hote = joindre_hote(c->place)) >= 0) relayer(c->ssl, c->fd, hote);
    ERR_clear_error();
    SSL_free(c->ssl);
    close(c->fd);
    /* Le port redevient libre après rendre_place : aucune autre connexion ne peut hériter de cette adresse. */
    rendre_place(c->place);
    if (hote >= 0) close(hote);
    free(c);
    return NULL;
}

static void accueillir(int ecoute) {
    struct sockaddr_storage ss;
    socklen_t l = sizeof(ss);
    int fd = accept4(ecoute, (struct sockaddr *)&ss, &l, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) return;
    char ip[64] = "";
    if (ss.ss_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)&ss)->sin_addr, ip, sizeof(ip));
    else if (ss.ss_family == AF_INET6) inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&ss)->sin6_addr, ip, sizeof(ip));
    int place = adresse_du_tailnet(ip) ? prendre_place(ip) : -1;
    if (place < 0) {
        close(fd);
        return;
    }
    int un = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &un, sizeof(un));
    connexion_t *c = calloc(1, sizeof(*c));
    pthread_mutex_lock(&R.mu);
    SSL *ssl = c && R.ctx ? SSL_new(R.ctx) : NULL;
    pthread_mutex_unlock(&R.mu);
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (ssl && SSL_set_fd(ssl, fd) == 1) {
        c->fd = fd;
        c->place = place;
        c->ssl = ssl;
        if (pthread_create(&t, &at, fil_connexion, c) == 0) {
            pthread_attr_destroy(&at);
            return;
        }
    }
    pthread_attr_destroy(&at);
    SSL_free(ssl);
    free(c);
    close(fd);
    rendre_place(place);
}

static void *fil_ecoute(void *arg) {
    (void)arg;
    int64_t prochain_tour = maintenant_ms() + TOUR_MS;
    int64_t prochaine_relecture = 0;
    while (!en_arret()) {
        struct pollfd p[TSCONNECT_TLS_IPS];
        for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) p[i] = (struct pollfd){ .fd = R.ecoutes[i].fd, .events = POLLIN };
        int r = poll(p, TSCONNECT_TLS_IPS, 500);
        for (int i = 0; r > 0 && i < TSCONNECT_TLS_IPS; ++i) if (p[i].revents & POLLIN) accueillir(p[i].fd);
        int64_t t = maintenant_ms();
        if (t < prochain_tour) continue;
        prochain_tour = t + TOUR_MS;
        reprendre_certificat();
        if (entretenir_ecoutes(NULL, 0) == 0 && t >= prochaine_relecture) {
            relire_adresses();
            prochaine_relecture = t + 15000;
        }
    }
    return NULL;
}

/* ------------------------------------------------------- marche / arrêt */

int tsconnect_tls_demarrer(const tsconnect_tls_cfg_t *cfg, char *err, size_t cap) {
    if (!cfg || !err || cap == 0) return -1;
    err[0] = '\0';
    if (tsconnect_tls_actif()) return 0;
    R.cfg = *cfg;
    R.port = cfg->port;
    R.arret = false;
    R.ctx = charger_certificat(cfg, &R.mtime_cert, &R.mtime_cle, err, cap);
    if (!R.ctx) return -1;
    for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) R.ecoutes[i] = (ecoute_t){ .fd = -1 };
    if (!relire_adresses()) snprintf(err, cap, "%s", tsc_t("no address on the tailnet", "pas d'adresse sur le tailnet"));
    else if (entretenir_ecoutes(err, cap) > 0) {
        if (pthread_create(&R.fil, NULL, fil_ecoute, NULL) == 0) {
            pthread_mutex_lock(&R.mu);
            R.actif = true;
            pthread_mutex_unlock(&R.mu);
            err[0] = '\0';
            return 0;
        }
        snprintf(err, cap, "%s", tsc_t("cannot start the listening thread", "fil d'écoute impossible"));
    } else if (!err[0]) {
        snprintf(err, cap, "%s", tsc_t("no network interface has the tailnet address (tailscaled in userspace mode?)",
                                       "aucune interface ne porte l'adresse du tailnet (tailscaled en mode userspace ?)"));
    }
    for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) if (R.ecoutes[i].fd >= 0) close(R.ecoutes[i].fd);
    SSL_CTX_free(R.ctx);
    R.ctx = NULL;
    return -1;
}

void tsconnect_tls_arreter(void) {
    if (!tsconnect_tls_actif()) return;
    pthread_mutex_lock(&R.mu);
    R.arret = true;
    pthread_mutex_unlock(&R.mu);
    pthread_join(R.fil, NULL);
    for (int i = 0; i < TSCONNECT_TLS_IPS; ++i) {
        if (R.ecoutes[i].fd >= 0) close(R.ecoutes[i].fd);
        R.ecoutes[i].fd = -1;
    }
    for (int tours = 0; tours < 60; ++tours) {       /* les connexions voient l'arrêt en 1 s au plus */
        pthread_mutex_lock(&R.mu);
        int n = R.n_connexions;
        pthread_mutex_unlock(&R.mu);
        if (n == 0) break;
        struct timespec p = { .tv_nsec = 50000000 };
        nanosleep(&p, NULL);
    }
    pthread_mutex_lock(&R.mu);
    SSL_CTX *ctx = R.ctx;
    R.ctx = NULL;
    R.actif = false;
    pthread_mutex_unlock(&R.mu);
    SSL_CTX_free(ctx);
}

bool tsconnect_tls_actif(void) {
    pthread_mutex_lock(&R.mu);
    bool a = R.actif;
    pthread_mutex_unlock(&R.mu);
    return a;
}

uint16_t tsconnect_tls_port(void) { return R.port; }
