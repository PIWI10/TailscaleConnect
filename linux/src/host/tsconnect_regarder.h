/* TailscaleConnect : regarder un autre ordinateur en direct sans rien y toucher ni couper celui qui s'en sert.
 * Ouvre sa page dans une fenêtre Chromium à part, rendue muette par tsconnect_regarder.js avant son chargement. */
#pragma once

#include "tr_tailscale.h"

#include <stdbool.h>
#include <stddef.h>

/* https://<nom>:7443 et rien d'autre (ni chemin, ni identifiants). */
bool tsconnect_regarder_url_valide(const char *url);

/* Adresse de l'ordinateur appelé ainsi : nom affiché, première partie du nom MagicDNS, nom entier ou IPv4.
 * Faux s'il est inconnu, hors ligne, ou si deux ordinateurs répondent à ce nom. */
bool tsconnect_regarder_trouver(const tr_ts_status_t *st, const char *quoi, char *url, size_t cap);

/* Réponse à un message du navigateur (protocole DevTools) : la suite de messages à lui envoyer, chacun fini par '\0',
 * et leur longueur totale dans *n. NULL si rien à répondre. À libérer. */
char *tsconnect_regarder_repondre(const char *message, const char *url, bool *page_ouverte, size_t *n);

/* Sous-commande « regarder » : -1 si argv[1] n'est pas « regarder », sinon le code de sortie. */
int tsconnect_regarder_cli(int argc, char **argv);
