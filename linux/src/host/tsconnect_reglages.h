/* TailscaleConnect : la liste des appareils autorisés et l'historique, pour la commande et le widget.
 *   tailscaleconnect liste [--json]                  appareils du tailnet, autorisés ou non
 *   tailscaleconnect autoriser <nom> [--regarder]    ajoute, ou change les droits
 *   tailscaleconnect retirer <nom>
 *   tailscaleconnect toujours <nom>                  l'accepter toujours, sans plus rien demander sur ce PC
 *   tailscaleconnect demander <nom>                  redemander l'accord
 *   tailscaleconnect historique [--json] [nombre]
 * Ces commandes lisent et écrivent les fichiers elles-mêmes : elles marchent aussi quand l'hôte est arrêté. */
#pragma once

#include "tr_tailscale.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum { TSC_LISTE_FAITE = 0, TSC_LISTE_INCHANGEE, TSC_LISTE_ILLISIBLE, TSC_LISTE_PLEINE } tsc_liste_t;

/* Nouveau texte de garde.json, tout le reste gardé (certificat, clés inconnues, ordre). À libérer par free. id : identifiant
 * Tailscale à épingler, NULL ou vide pour ne pas y toucher. */
char *tsconnect_reglages_autoriser(const char *json, const char *nom, const char *id, bool controle, tsc_liste_t *resultat);
/* « Toujours accepter » (sans_demander) ou non ; droits et reste inchangés. La garde exige un identifiant : id est écrit s'il manque. */
char *tsconnect_reglages_confiance(const char *json, const char *nom, const char *id, bool sans_demander, tsc_liste_t *resultat);
/* Change « accord_sur_le_pc », et lui seul. NULL si le texte est illisible. À libérer par free. */
char *tsconnect_reglages_accord(const char *json, bool demander);
char *tsconnect_reglages_retirer(const char *json, const char *nom, tsc_liste_t *resultat);

/* {"appareils":[{nom, os, ip, en_ligne, connu, autorise, controle, sans_demander}]} (sans_demander : ce PC ne demandera rien, par ce choix ou parce qu'il ne demande à personne) ; autorisés d'abord. st peut être NULL. À libérer par free. */
char *tsconnect_liste_json(const char *reglages, const tr_ts_status_t *st);

/* {"evenements":[{quand, genre, appareil, texte, duree_s, fois}]}, du plus récent au plus ancien. À libérer par free. */
char *tsconnect_historique_json(const char *journal, size_t max);

/* Les commandes « toujours » et « demander ». Renvoie le code de sortie. */
int tsconnect_changer_confiance(const char *prog, const char *nom, bool sans_demander);
int tsconnect_reglages_cli(int argc, char **argv);
