/* TailscaleConnect : sonde TCP des autres PC et JSON de « Mes appareils ». */
#include "tsconnect_appareils.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int nb_echecs = 0;
#define VERIF(c) do { if (!(c)) { fprintf(stderr, "ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #c); nb_echecs++; } } while (0)

static int ecouter(uint16_t *port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd < 0 || bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(fd, 4) != 0) return -1;
    socklen_t l = sizeof(sa);
    getsockname(fd, (struct sockaddr *)&sa, &l);
    *port = ntohs(sa.sin_port);
    return fd;
}

int main(void) {
    /* Sonde : un port qui écoute, puis le même port fermé, et une adresse invalide. */
    uint16_t port = 0;
    int ecoute = ecouter(&port);
    VERIF(ecoute >= 0);
    char ips[3][64] = { "127.0.0.1", "pas-une-ip", "127.0.0.1" };
    bool ouvert[3];
    int n = tsconnect_sonder_ports((const char (*)[64])ips, 3, port, 500, ouvert);
    VERIF(n == 2 && ouvert[0] && !ouvert[1] && ouvert[2]);
    close(ecoute);
    n = tsconnect_sonder_ports((const char (*)[64])ips, 1, port, 500, ouvert);
    VERIF(n == 0 && !ouvert[0]);

    VERIF(tsconnect_est_ordinateur("linux") && tsconnect_est_ordinateur("windows") && tsconnect_est_ordinateur("macOS"));
    VERIF(!tsconnect_est_ordinateur("android") && !tsconnect_est_ordinateur("iOS") && !tsconnect_est_ordinateur(""));

    /* JSON : seuls les ordinateurs en ligne avec une IPv4 ; noms échappés. */
    static tr_ts_status_t st;
    memset(&st, 0, sizeof(st));
    st.peer_count = 4;
    snprintf(st.peers[0].hostname, 128, "bureau"); snprintf(st.peers[0].os, 32, "windows");
    snprintf(st.peers[0].ipv4, 64, "100.64.0.5"); snprintf(st.peers[0].dns, 256, "bureau.exemple.ts.net");
    st.peers[0].online = true;
    snprintf(st.peers[1].hostname, 128, "pixel"); snprintf(st.peers[1].os, 32, "android");
    snprintf(st.peers[1].ipv4, 64, "100.64.0.6"); st.peers[1].online = true;
    snprintf(st.peers[2].hostname, 128, "eteint"); snprintf(st.peers[2].os, 32, "linux");
    snprintf(st.peers[2].ipv4, 64, "100.64.0.7"); st.peers[2].online = false;
    snprintf(st.peers[3].hostname, 128, "mac\"<b>"); snprintf(st.peers[3].os, 32, "macOS");
    snprintf(st.peers[3].ipv4, 64, "100.64.0.8"); st.peers[3].online = true;
    bool actif[4] = { true, true, true, false };
    char out[4096];
    VERIF(tsconnect_appareils_json(&st, actif, 7443, out, sizeof(out)) > 0);
    VERIF(strstr(out, "\"nom\":\"bureau\",\"os\":\"windows\",\"ip\":\"100.64.0.5\",\"url\":\"https://bureau.exemple.ts.net:7443\",\"actif\":true") != NULL);
    VERIF(strstr(out, "pixel") == NULL);
    VERIF(strstr(out, "eteint") == NULL);
    VERIF(strstr(out, "\"nom\":\"mac\\\"<b>\"") != NULL);
    VERIF(strstr(out, "\"url\":\"\",\"actif\":false") != NULL);
    VERIF(tsconnect_appareils_json(&st, actif, 7443, out, 16) == -1);

    if (nb_echecs) { fprintf(stderr, "%d échec(s)\n", nb_echecs); return 1; }
    puts("test_tsconnect_appareils : OK");
    return 0;
}
