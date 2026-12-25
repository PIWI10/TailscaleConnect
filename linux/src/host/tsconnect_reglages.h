/* TailscaleConnect : la liste des appareils autorisés et l'historique, pour la commande et le widget.
 *   tailscaleconnect liste [--json]                  appareils du tailnet, autorisés ou non
 *   tailscaleconnect autoriser <nom> [--regarder]    ajoute, ou change les droits
 *   tailscaleconnect retirer <nom>
 *   tailscaleconnect toujours <nom>                  l'accepter toujours, sans plus rien demander sur ce PC
 *   tailscaleconnect demander <nom>                  redemander l'accord
 *   tailscaleconnect historique [--json] [nombre]
 * Ces commandes lisent et écrivent les fichiers elles-mêmes : elles marchent aussi quand l'hôte est arrêté. Ce qu'elles écrivent se
 * décide dans shared/tsconnect/tsc_liste.c, commun aux trois systèmes. */
#pragma once

#include "tsc_liste.h"

/* action : voir tsc_liste_changer. Écrit, note au journal, affiche. Renvoie le code de sortie. */
int tsconnect_changer_liste(const char *prog, const char *nom, const char *action);
int tsconnect_reglages_cli(int argc, char **argv);
