/* TailscaleConnect : où sont ses fichiers (dossiers XDG), et comment les écrire sans jamais en laisser la moitié. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

void tsconnect_dossier_xdg(const char *variable, const char *defaut, const char *sous, char *out, size_t cap);
void tsconnect_creer_parents(const char *chemin);
void tsconnect_maintenant_iso(char *out, size_t cap);

/* Remplace le contenu d'un coup, en gardant les droits du fichier et le lien symbolique s'il en est un. */
bool tsconnect_remplacer(const char *chemin, const char *texte);

/* Lit au plus max octets, depuis la fin si `fin`. NULL si illisible ; à libérer par free. */
char *tsconnect_lire(const char *chemin, size_t max, bool fin, size_t *longueur);
