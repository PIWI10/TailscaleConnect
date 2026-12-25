/* TailscaleConnect : HTTPS fait par l'hôte lui-même, sans `tailscale serve` ni certificat ts.net.
 *
 * Sert quand le tailnet n'est pas géré par Tailscale Inc. (Headscale) : `tailscale cert` et
 * `tailscale serve --https` y sont refusés. On écoute seulement sur les adresses du tailnet de ce PC, liés à
 * son interface, avec un certificat fourni par l'utilisateur. Une fois déchiffrés, les octets partent tels
 * quels vers le serveur local : aucun en-tête n'est lu ni ajouté. L'adresse de l'appelant vient de la socket
 * et se retrouve par le port local de la connexion ; un en-tête X-Forwarded-For envoyé par lui est ignoré. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TSCONNECT_TLS_IPS 2

typedef struct {
    char certificat[1024];   /* chaîne complète, PEM */
    char cle[1024];          /* clé privée, PEM, lisible par son propriétaire seul */
    char nom[256];           /* nom que le certificat doit couvrir (nom MagicDNS de ce PC) */
    uint16_t port;           /* port public sur le tailnet */
    uint16_t port_local;     /* serveur HTTP de l'hôte sur 127.0.0.1 */
    /* Adresses du tailnet de ce PC (IPv4, IPv6) ; rappelée si elles disparaissent. Renvoie leur nombre. */
    int (*adresses)(char ips[TSCONNECT_TLS_IPS][64]);
} tsconnect_tls_cfg_t;

/* 0 si l'écoute est ouverte ; sinon -1 et une phrase dans err. */
int tsconnect_tls_demarrer(const tsconnect_tls_cfg_t *cfg, char *err, size_t cap);
void tsconnect_tls_arreter(void);
bool tsconnect_tls_actif(void);

/* Port réellement écouté (utile aux tests, avec port = 0). */
uint16_t tsconnect_tls_port(void);

/* Si la connexion locale peer_ip:peer_port vient de ce relais, écrit l'adresse de l'appelant et renvoie vrai. */
/* À appeler au tout début de chaque requête, sur le fil qui la traite. */
void tsconnect_tls_requete(const char *peer_ip, uint16_t peer_port);
bool tsconnect_tls_appelant(const char *peer_ip, uint16_t peer_port, char *out, size_t cap);
