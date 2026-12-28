#include "tsconnect_publier.h"
#include "tsc_langue.h"

#include "tr_tailscale.h"
#include "tsconnect_garde.h"
#include "tsconnect_tls.h"

#include <stdio.h>
#include <string.h>

static int adresses_du_tailnet(char ips[TSCONNECT_TLS_IPS][64]) {
    static tr_ts_status_t st;   /* gros ; jamais appelé par deux fils à la fois (démarrage, puis fil d'écoute) */
    if (tr_tailscale_query(&st, 0) != 0 || !st.running) return 0;
    int n = 0;
    if (st.ipv4[0]) snprintf(ips[n++], 64, "%s", st.ipv4);
    if (st.ipv6[0]) snprintf(ips[n++], 64, "%s", st.ipv6);
    return n;
}

int tsconnect_publier(uint16_t port_local, uint16_t port_https, char *err, size_t cap) {
    tsconnect_tls_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    if (!tsconnect_garde_certificat(cfg.certificat, sizeof(cfg.certificat), cfg.cle, sizeof(cfg.cle))) {
        return tr_tailscale_serve_start(port_local, port_https, err, cap);
    }
    static tr_ts_status_t st;
    if (tr_tailscale_query(&st, port_https) != 0 || !st.running || !st.dns[0]) {
        snprintf(err, cap, "%s", tsc_t("no MagicDNS name found for this computer", "nom MagicDNS de ce PC introuvable"));
        return -1;
    }
    snprintf(cfg.nom, sizeof(cfg.nom), "%s", st.dns);
    cfg.port = port_https ? port_https : TR_TS_DEFAULT_HTTPS_PORT;
    cfg.port_local = port_local;
    cfg.adresses = adresses_du_tailnet;
    if (tsconnect_tls_demarrer(&cfg, err, cap) != 0) return -1;
    fprintf(stderr, tsc_t("[tailscaleconnect] built-in HTTPS: https://%s:%u (certificate from garde.json, no tailscale serve)\n",
                          "[tailscaleconnect] HTTPS intégré : https://%s:%u (certificat de garde.json, sans tailscale serve)\n"),
            cfg.nom, (unsigned)cfg.port);
    return 0;
}

int tsconnect_depublier(uint16_t port_https) {
    if (tsconnect_tls_actif()) {
        tsconnect_tls_arreter();
        return 0;
    }
    return tr_tailscale_serve_stop(port_https);
}
