/* TailscaleConnect : garde absente, pour les tests d'origine qui vérifient les règles de TailRemote toutes seules.
 * La vraie garde est vérifiée par test_tsc_garde et par banc_garde.sh, sur le programme entier. */
#include "host/tsconnect_garde.h"
#include "host/tsconnect_tls.h"

bool tsconnect_garde_requete(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req, bool direct, bool local,
                             bool direct_authentifie) {
    (void)host; (void)conn; (void)req; (void)direct; (void)local; (void)direct_authentifie;
    return false;
}
bool tsconnect_garde_refuse_direct(tailhttp_conn_t *conn, const tailhttp_req_t *req) { (void)conn; (void)req; return false; }
bool tsconnect_tls_appelant(const char *ip, uint16_t port, char *out, size_t cap) { (void)ip; (void)port; (void)out; (void)cap; return false; }
bool tsconnect_garde_appelant_coupe(void) { return false; }
void tsconnect_tls_requete(const char *ip, uint16_t port) { (void)ip; (void)port; }
