#pragma once

/*
 * TailscaleConnect — la garde : qui a le droit d'entrer, et à quelles conditions.
 *
 * Tout ce que TailscaleConnect ajoute au contrôle d'accès de TailRemote vit ici, branché à
 * l'hôte par quelques appels seulement (voir docs/TAILSCALECONNECT.md) :
 *   - liste blanche d'appareils (nom Tailscale résolu par `tailscale whois`) ;
 *   - accord sur le PC à chaque nouvelle connexion (notification Accepter / Refuser) ;
 *   - mode « regarder seulement » par appareil ;
 *   - bordure rouge et notification pendant une session, coupure générale ;
 *   - journal des connexions (JSON Lines) ;
 *   - réglages : ~/.config/tailscaleconnect/garde.json (relu dès qu'il change).
 */

#include <stdbool.h>
#include <stddef.h>

#include "tailhttp/tailhttp.h"

typedef struct tr_host tr_host_t;

/* Charge les réglages (crée le fichier par défaut) et lance la surveillance des sessions. */
void tsconnect_garde_demarrer(tr_host_t *host);
/* Arrête la surveillance et remet la bordure d'origine si elle avait été changée. */
void tsconnect_garde_arreter(void);

/* Réglage « verifier_maj » : faux par défaut, aucun appel vers les serveurs de TailRemote. */
bool tsconnect_garde_verifier_maj(void);

/* Réglage « certificat » : {"fichier": "…", "cle": "…"}. Vrai s'il est présent ; l'hôte fait alors lui-même le
 * HTTPS (tsconnect_tls.h) au lieu de `tailscale serve`. « ~/ » est accepté. */
bool tsconnect_garde_certificat(char *fichier, size_t cap_fichier, char *cle, size_t cap_cle);

/*
 * Filtre une requête HTTP avant le routage de l'hôte. Renvoie vrai si la requête a
 * déjà reçu sa réponse (refus, attente expirée ou route /api/tailscaleconnect/ locale) : l'hôte
 * ne doit alors plus rien faire. Peut bloquer jusqu'à ~55 s en attendant un accord.
 */
bool tsconnect_garde_requete(tr_host_t *host, tailhttp_conn_t *conn, const tailhttp_req_t *req,
                           bool direct, bool local, bool direct_authentifie);

/* Requête arrivée par le mode « réseau local » : la refuse (vrai) tant que reseau_local est faux. */
bool tsconnect_garde_refuse_direct(tailhttp_conn_t *conn, const tailhttp_req_t *req);

/* Vrai si l'appareil connecté depuis cette IP n'a le droit que de regarder.
 * Bloque par défaut : seule une session du PC lui-même ou d'un appareil « contrôle » passe. */
bool tsconnect_garde_lecture_seule(const char *ip);
/* Pendant un long envoi : l'appelant de la requête traitée par ce fil a-t-il perdu ses droits depuis ? Faux pour ce PC. */
bool tsconnect_garde_appelant_coupe(void);

/* Sous-commandes `couper`, `accepter`, `refuser`, `garde`. Renvoie -1 si argv[1] n'en est pas une. */
int tsconnect_cli(int argc, char **argv);

/* Exposé pour les tests : bordure Hyprland « AARRGGBB … 45deg » -> table Lua de hl.config. */
bool tsconnect_bordure_vers_lua(const char *gradient, char *out, size_t cap);
