#include "tsconnect_appareils.h"
#include "tsc_langue.h"

#include "tr_json.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

bool tsconnect_est_ordinateur(const char *os) {
    if (!os || !os[0]) return false;
    return strcasecmp(os, "linux") == 0 || strcasecmp(os, "windows") == 0 || strcasecmp(os, "macos") == 0;
}

static int64_t maintenant_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int tsconnect_sonder_ports(const char (*ips)[64], size_t n, uint16_t port, int timeout_ms, bool *ouvert) {
    if (!ips || !ouvert || n == 0) return 0;
    struct pollfd *pf = calloc(n, sizeof(*pf));
    if (!pf) return 0;
    int en_cours = 0, nb_ouverts = 0;
    for (size_t i = 0; i < n; ++i) {
        ouvert[i] = false;
        pf[i].fd = -1;
        struct sockaddr_in sa;
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_port = htons(port);
        if (inet_pton(AF_INET, ips[i], &sa.sin_addr) != 1) continue;
        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0) continue;
        int rc = connect(fd, (struct sockaddr *)&sa, sizeof(sa));
        if (rc == 0) {
            ouvert[i] = true;
            nb_ouverts++;
            close(fd);
            continue;
        }
        if (errno != EINPROGRESS) {
            close(fd);
            continue;
        }
        pf[i].fd = fd;
        pf[i].events = POLLOUT;
        en_cours++;
    }
    int64_t limite = maintenant_ms() + (timeout_ms > 0 ? timeout_ms : 800);
    while (en_cours > 0) {
        int reste = (int)(limite - maintenant_ms());
        if (reste <= 0) break;
        int r = poll(pf, n, reste);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        for (size_t i = 0; i < n; ++i) {
            if (pf[i].fd < 0 || !pf[i].revents) continue;
            int err = 0;
            socklen_t len = sizeof(err);
            if (getsockopt(pf[i].fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
                ouvert[i] = true;
                nb_ouverts++;
            }
            close(pf[i].fd);
            pf[i].fd = -1;
            en_cours--;
        }
    }
    for (size_t i = 0; i < n; ++i) if (pf[i].fd >= 0) close(pf[i].fd);
    free(pf);
    return nb_ouverts;
}

int tsconnect_appareils_json(const tr_ts_status_t *st, const bool *actif, uint16_t port, char *out, size_t cap) {
    if (!st || !out || cap == 0) return -1;
    tr_jb_t jb;
    tr_jb_init(&jb, 1024);
    tr_jb_obj_begin(&jb);
    tr_jb_key(&jb, "appareils");
    tr_jb_arr_begin(&jb);
    for (size_t i = 0; i < st->peer_count && i < TR_TS_MAX_PEERS; ++i) {
        const tr_ts_peer_t *p = &st->peers[i];
        if (!p->online || !tsconnect_est_ordinateur(p->os) || !p->ipv4[0]) continue;
        char nom[128];
        snprintf(nom, sizeof(nom), "%s", p->hostname[0] ? p->hostname : p->dns);
        char *point = p->hostname[0] ? NULL : strchr(nom, '.');
        if (point) *point = '\0';
        char url[300] = "";
        if (p->dns[0]) snprintf(url, sizeof(url), "https://%s:%u", p->dns, (unsigned)port);
        tr_jb_obj_begin(&jb);
        tr_jb_kv_str(&jb, "nom", nom);
        tr_jb_kv_str(&jb, "os", p->os);
        tr_jb_kv_str(&jb, "ip", p->ipv4);
        tr_jb_kv_str(&jb, "url", url);
        tr_jb_key(&jb, "actif");
        tr_jb_bool(&jb, actif ? actif[i] : false);
        tr_jb_obj_end(&jb);
    }
    tr_jb_arr_end(&jb);
    tr_jb_obj_end(&jb);
    size_t len = 0;
    char *json = tr_jb_take(&jb, &len);
    int n = -1;
    if (json && len + 1 <= cap) {
        memcpy(out, json, len);
        out[len] = '\0';
        n = (int)len;
    }
    free(json);
    return n;
}

int tsconnect_appareils_cli(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "appareils") != 0) return -1;
    bool json = false;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0) json = true;
        else {
            fprintf(stderr, tsc_t("Usage: %s computers [--json]\n", "Usage : %s appareils [--json]\n"), argv[0]);
            return 2;
        }
    }
    static tr_ts_status_t st;   /* gros (64 pairs) : hors de la pile */
    if (tr_tailscale_query(&st, TR_TS_DEFAULT_HTTPS_PORT) != 0 || !st.running) {
        if (json) { puts("{\"appareils\":[]}"); return 0; }
        fprintf(stderr, "%s\n", tsc_t("Tailscale is not connected.", "Tailscale n'est pas connecté."));
        return 1;
    }
    static char ips[TR_TS_MAX_PEERS][64];
    bool sonde[TR_TS_MAX_PEERS] = { false };
    bool actif[TR_TS_MAX_PEERS] = { false };
    size_t idx[TR_TS_MAX_PEERS];
    size_t n = 0;
    for (size_t i = 0; i < st.peer_count && i < TR_TS_MAX_PEERS; ++i) {
        const tr_ts_peer_t *p = &st.peers[i];
        if (!p->online || !tsconnect_est_ordinateur(p->os) || !p->ipv4[0]) continue;
        snprintf(ips[n], sizeof(ips[n]), "%s", p->ipv4);
        idx[n++] = i;
    }
    tsconnect_sonder_ports((const char (*)[64])ips, n, TR_TS_DEFAULT_HTTPS_PORT, 900, sonde);
    for (size_t k = 0; k < n; ++k) actif[idx[k]] = sonde[k];
    static char sortie[65536];
    if (tsconnect_appareils_json(&st, actif, TR_TS_DEFAULT_HTTPS_PORT, sortie, sizeof(sortie)) < 0) {
        if (json) { puts("{\"appareils\":[]}"); return 0; }
        return 1;
    }
    if (json) {
        puts(sortie);
        return 0;
    }
    if (n == 0) {
        puts(tsc_t("No other computer online on your tailnet.", "Aucun autre ordinateur en ligne sur le tailnet."));
        return 0;
    }
    for (size_t k = 0; k < n; ++k) {
        const tr_ts_peer_t *p = &st.peers[idx[k]];
        printf("  %-24s %-8s %s\n", p->hostname[0] ? p->hostname : p->ipv4, p->os,
               sonde[k] ? tsc_t("TailscaleConnect running", "TailscaleConnect actif") : "—");
        if (sonde[k] && p->dns[0]) printf("  %-24s          https://%s:%u\n", "", p->dns, (unsigned)TR_TS_DEFAULT_HTTPS_PORT);
    }
    return 0;
}
