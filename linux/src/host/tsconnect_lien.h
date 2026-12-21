/* TailscaleConnect : lien de connexion (https://<pc>.<tailnet>.ts.net:7443) et son QR code,
 * pour le widget de la barre et le terminal. Marche même TailscaleConnect arrêté. */
#pragma once

#include <stddef.h>

/* Écrit {"pret":true,"url":"…","taille":N,"modules":"0101…"} (modules ligne par ligne,
 * 1 = sombre) dans out. url NULL ou vide : {"pret":false,"raison":"…"}.
 * Renvoie la longueur écrite, ou -1 si out est trop petit ou l'URL inencodable. */
int tsconnect_lien_json(const char *url, const char *raison, char *out, size_t cap);

/* Sous-commande « lien » : renvoie -1 si argv[1] n'est pas « lien », sinon le code de sortie. */
int tsconnect_lien_cli(int argc, char **argv);
