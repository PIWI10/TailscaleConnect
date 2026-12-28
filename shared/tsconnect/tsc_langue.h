/* TailscaleConnect : la langue de ce que lit l'utilisateur, commune à Linux, Windows et macOS.
 *
 * Chaque texte est écrit une seule fois, dans ses deux langues, là où il sert : tsc_t("Refuse", "Refuser"). Français si le système
 * est en français, anglais sinon. Les identifiants (clés JSON, états, événements du journal, routes) ne se traduisent pas.
 * scripts/tailscaleconnect-langue.py refuse un texte français qui n'aurait pas son anglais. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* « fr », « fr-CA », « fr_FR.UTF-8 » : français. Tout le reste, vide ou NULL : anglais. */
bool tsc_langue_est_fr(const char *code);
void tsc_langue_choisir(const char *code);
bool tsc_langue_fr(void);
/* Le code à mettre dans <html lang="…">. */
const char *tsc_langue_code(void);
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format_arg(1), format_arg(2)))      /* les %s des deux langues sont vérifiés par le compilateur */
#endif
const char *tsc_t(const char *en, const char *fr);

/* La règle de Linux : TSCONNECT_LANGUE d'abord (le widget y met la langue d'Omarchy), puis LC_ALL, LC_MESSAGES, LANG, et LANGUAGE devant
 * eux sauf en locale C. Rend le code choisi, "" si rien n'est réglé. lire : getenv, ou autre chose dans les tests. */
const char *tsc_langue_du_systeme(char *(*lire)(const char *));

/* Les commandes et leurs options ont un nom anglais et un nom français, acceptés tous les deux partout : le français est celui du code.
 * Rend le nom français, ou le mot lui-même s'il n'est pas à nous. */
const char *tsc_commande(const char *mot);
const char *tsc_option(const char *mot);
/* Le nom à montrer, dans la langue choisie. */
const char *tsc_commande_montree(const char *fr);

/* Ce que le journal garde en français (« ce PC », « regarder seulement »…) et qui se montre dans la langue choisie. Un texte inconnu,
 * un nom d'appareil par exemple, revient tel quel. */
const char *tsc_journal_traduit(const char *texte);
/* L'état d'une demande (« en_attente »…) comme il se dit ; un état inconnu revient tel quel. */
const char *tsc_etat_montre(const char *etat);
/* « 2026-12-24T21:04:00+0100 » : « Dec 24 21:04 » ou « 24/12 21:04 ». Rend out, vide si ce n'est pas une date. */
const char *tsc_date_montree(const char *quand, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
