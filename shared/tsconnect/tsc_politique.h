/* TailscaleConnect : ce que TailRemote fait d'office et que ce projet ne fait jamais. Commun à Linux et Windows ;
 * macOS a les mêmes choix dans Politique.swift. Vérifié par scripts/tailscaleconnect-amont.sh à chaque reprise. */
#pragma once

/* Annoncer le nom du PC et son adresse à tout le réseau local (mDNS / Bonjour, TailRemote 2.4). */
#define TSC_ANNONCER_SUR_LE_RESEAU 0

/* Ouvrir le mode réseau local quand Tailscale n'est pas installé (TailRemote 2.4). Il faut l'avoir demandé. */
#define TSC_RESEAU_LOCAL_D_OFFICE 0

/* Installer les mises à jour de TailRemote : elles remplaceraient cet hôte par un hôte sans garde. */
#define TSC_MISES_A_JOUR_DE_TAILREMOTE 0
