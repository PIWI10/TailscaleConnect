/* TailscaleConnect : relais HTTPS intégré, sur 127.0.0.1 (TSCONNECT_TLS_ESSAI) avec des certificats jetables. */
#include "tsconnect_tls.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

static char dossier[] = "/tmp/tsconnect-tls-XXXXXX";
static char f_cert[128], f_cle[128];

static void ecrire_certificat(const char *nom, long serie, long duree_s) {
    EVP_PKEY *k = EVP_EC_gen("P-256");
    X509 *x = X509_new();
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), serie);
    X509_gmtime_adj(X509_getm_notBefore(x), -7200);
    X509_gmtime_adj(X509_getm_notAfter(x), duree_s);
    X509_set_pubkey(x, k);
    X509_NAME *n = X509_NAME_new();
    X509_NAME_add_entry_by_txt(n, "CN", MBSTRING_ASC, (const unsigned char *)"essai", -1, -1, 0);
    X509_set_subject_name(x, n);
    X509_set_issuer_name(x, n);
    char san[300];
    snprintf(san, sizeof(san), "DNS:%s", nom);
    X509_EXTENSION *e = X509V3_EXT_conf_nid(NULL, NULL, NID_subject_alt_name, san);
    X509_add_ext(x, e, -1);
    X509_sign(x, k, EVP_sha256());
    FILE *f = fopen(f_cert, "w");
    PEM_write_X509(f, x);
    fclose(f);
    f = fopen(f_cle, "w");
    PEM_write_PrivateKey(f, k, NULL, NULL, 0, NULL, NULL);
    fclose(f);
    chmod(f_cle, 0600);
    X509_EXTENSION_free(e);
    X509_NAME_free(n);
    X509_free(x);
    EVP_PKEY_free(k);
}

/* Serveur local : renvoie en écho tout ce qu'il reçoit, et note qui le relais dit être l'appelant. */
static int serveur = -1;
static char appelant_vu[64];

static void *echo(void *arg) {
    int fd = (int)(intptr_t)arg;
    char b[16384];
    ssize_t r;
    while ((r = recv(fd, b, sizeof(b), 0)) > 0) {
        for (ssize_t o = 0; o < r;) {
            ssize_t w = send(fd, b + o, (size_t)(r - o), MSG_NOSIGNAL);
            if (w <= 0) { close(fd); return NULL; }
            o += w;
        }
    }
    close(fd);
    return NULL;
}

static void *servir(void *arg) {
    (void)arg;
    for (;;) {
        struct sockaddr_in s;
        socklen_t l = sizeof(s);
        int fd = accept(serveur, (struct sockaddr *)&s, &l);
        if (fd < 0) return NULL;
        char ip[64];
        inet_ntop(AF_INET, &s.sin_addr, ip, sizeof(ip));
        if (!tsconnect_tls_appelant(ip, ntohs(s.sin_port), appelant_vu, sizeof(appelant_vu))) strcpy(appelant_vu, "?");
        pthread_t t;
        if (pthread_create(&t, NULL, echo, (void *)(intptr_t)fd) == 0) pthread_detach(t);
    }
}

static int joindre(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in s = { .sin_family = AF_INET, .sin_port = htons(port) };
    s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    struct timeval tv = { .tv_sec = 5 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (connect(fd, (struct sockaddr *)&s, sizeof(s)) != 0) { close(fd); return -1; }
    return fd;
}

static SSL *client(SSL_CTX *ctx, uint16_t port, long *serie) {
    int fd = joindre(port);
    if (fd < 0) return NULL;
    SSL *ssl = SSL_new(ctx);
    SSL_set_fd(ssl, fd);
    if (SSL_connect(ssl) != 1) { SSL_free(ssl); close(fd); return NULL; }
    if (serie) {
        X509 *x = SSL_get1_peer_certificate(ssl);
        *serie = x ? ASN1_INTEGER_get(X509_get0_serialNumber(x)) : -1;
        X509_free(x);
    }
    return ssl;
}

static void raccrocher(SSL *ssl) {
    if (!ssl) return;
    int fd = SSL_get_fd(ssl);
    SSL_shutdown(ssl);
    SSL_free(ssl);
    close(fd);
}

static int adresses(char ips[TSCONNECT_TLS_IPS][64]) {
    strcpy(ips[0], "127.0.0.1");
    return 1;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    if (!mkdtemp(dossier)) return 1;
    snprintf(f_cert, sizeof(f_cert), "%s/c.pem", dossier);
    snprintf(f_cle, sizeof(f_cle), "%s/k.pem", dossier);

    serveur = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in s = { .sin_family = AF_INET };
    s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t l = sizeof(s);
    VERIF(bind(serveur, (struct sockaddr *)&s, sizeof(s)) == 0 && listen(serveur, 16) == 0);
    getsockname(serveur, (struct sockaddr *)&s, &l);
    pthread_t t;
    pthread_create(&t, NULL, servir, NULL);

    tsconnect_tls_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    snprintf(cfg.certificat, sizeof(cfg.certificat), "%s", f_cert);
    snprintf(cfg.cle, sizeof(cfg.cle), "%s", f_cle);
    snprintf(cfg.nom, sizeof(cfg.nom), "atelier.tc.exemple.test");
    cfg.port_local = ntohs(s.sin_port);
    cfg.adresses = adresses;
    char err[256];

    /* Refus nets : fichier absent, mauvais nom, expiré, clé lisible par d'autres. */
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == -1 && strstr(err, "not found"));
    ecrire_certificat("autre.exemple.test", 1, 86400);
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == -1 && strstr(err, "does not cover"));
    ecrire_certificat("atelier.tc.exemple.test", 1, -60);
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == -1 && strstr(err, "has expired"));
    ecrire_certificat("*.tc.exemple.test", 1, 86400);
    chmod(f_cle, 0640);
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == -1 && strstr(err, "chmod 600"));
    chmod(f_cle, 0600);
    VERIF(!tsconnect_tls_actif());
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == 0);
    VERIF(tsconnect_tls_actif());
    uint16_t port = tsconnect_tls_port();
    VERIF(port != 0);

    /* Octets intacts ; l'appelant vient de la socket, pas de l'en-tête qu'il envoie. */
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    long serie = 0;
    SSL *c = client(ctx, port, &serie);
    VERIF(c != NULL && serie == 1);
    const char *req = "GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 100.64.0.99\r\n\r\n";
    char rep[256] = "";
    if (c) {
        VERIF(SSL_write(c, req, (int)strlen(req)) == (int)strlen(req));
        int r = SSL_read(c, rep, sizeof(rep) - 1);
        VERIF(r == (int)strlen(req) && memcmp(rep, req, strlen(req)) == 0);
        VERIF(strcmp(appelant_vu, "127.0.0.1") == 0);
    }
    /* Une connexion locale qui ne vient pas du relais n'a pas d'appelant, même vers le même serveur. */
    int nue = joindre(cfg.port_local);
    struct timespec p = { .tv_nsec = 200000000 };
    nanosleep(&p, NULL);
    VERIF(strcmp(appelant_vu, "?") == 0);
    close(nue);
    VERIF(!tsconnect_tls_appelant("127.0.0.2", port, NULL, 0) && !tsconnect_tls_appelant("127.0.0.1", 0, NULL, 0));

    /* 8 Mo aller-retour, par blocs plus gros que les tampons du relais. */
    const size_t total = 8u << 20, bloc = 100000;
    unsigned char *a = malloc(total), *b = malloc(total);
    for (size_t i = 0; i < total; ++i) a[i] = (unsigned char)(i * 31 + (i >> 13));
    size_t recu = 0;
    for (size_t o = 0; c && o < total; o += bloc) {
        size_t n = total - o < bloc ? total - o : bloc;
        if (SSL_write(c, a + o, (int)n) != (int)n) break;
        while (recu < o + n) {
            int r = SSL_read(c, b + recu, (int)(o + n - recu));
            if (r <= 0) goto fini;
            recu += (size_t)r;
        }
    }
fini:
    VERIF(recu == total && memcmp(a, b, total) == 0);
    free(a);
    free(b);

    /* HTTP en clair sur le port HTTPS : raccroché, rien n'arrive au serveur. */
    strcpy(appelant_vu, "-");
    int clair = joindre(port);
    VERIF(send(clair, req, strlen(req), MSG_NOSIGNAL) > 0);
    char poubelle[512];
    ssize_t r;
    while ((r = recv(clair, poubelle, sizeof(poubelle), 0)) > 0) {}
    VERIF(strcmp(appelant_vu, "-") == 0);
    close(clair);

    /* Certificat renouvelé : repris sans relance, la connexion ouverte continue. */
    ecrire_certificat("atelier.tc.exemple.test", 2, 86400);
    for (int i = 0; i < 40 && serie != 2; ++i) {
        nanosleep(&p, NULL);
        raccrocher(client(ctx, port, &serie));
    }
    VERIF(serie == 2);
    if (c) VERIF(SSL_write(c, "ok", 2) == 2 && SSL_read(c, rep, sizeof(rep)) == 2);

    /* Arrêt : tout est fermé en quelques secondes, et on peut relancer. */
    time_t avant = time(NULL);
    tsconnect_tls_arreter();
    VERIF(time(NULL) - avant <= 3 && !tsconnect_tls_actif());
    VERIF(joindre(port) < 0);
    raccrocher(c);
    VERIF(tsconnect_tls_demarrer(&cfg, err, sizeof(err)) == 0);
    tsconnect_tls_arreter();

    SSL_CTX_free(ctx);
    unlink(f_cert);
    unlink(f_cle);
    rmdir(dossier);
    if (nb_echecs) { fprintf(stderr, "%d échec(s)\n", nb_echecs); return 1; }
    puts("test_tsconnect_tls : OK");
    return 0;
}
