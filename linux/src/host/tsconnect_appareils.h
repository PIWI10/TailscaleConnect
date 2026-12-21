/* TailscaleConnect : « Mes appareils », comme le panneau de TailRemote, sans passer par la garde des autres PC.
 * On regarde seulement si le port 7443 d'un ordinateur du tailnet accepte une connexion TCP : rien n'atteint
 * leur serveur HTTP, donc ni demande d'accès ni ligne de journal là-bas. */
#pragma once

#include "tr_tailscale.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Essaie en parallèle une connexion TCP vers chaque ip:port (IPv4), au plus timeout_ms en tout.
 * ouvert[i] = true si la connexion a abouti. Renvoie le nombre de ports ouverts. */
int tsconnect_sonder_ports(const char (*ips)[64], size_t n, uint16_t port, int timeout_ms, bool *ouvert);

/* Ordinateurs en ligne du tailnet (Linux, Windows, macOS ; pas les téléphones), avec actif[i] pour chacun
 * des pairs de st (même indice). Écrit {"appareils":[{"nom","os","ip","url","actif"}…]}. Renvoie la longueur ou -1. */
int tsconnect_appareils_json(const tr_ts_status_t *st, const bool *actif, uint16_t port, char *out, size_t cap);

/* Est-ce un ordinateur (et non un téléphone ou une tablette) ? */
bool tsconnect_est_ordinateur(const char *os);

/* Sous-commande « appareils » : -1 si argv[1] n'est pas « appareils », sinon le code de sortie. */
int tsconnect_appareils_cli(int argc, char **argv);
