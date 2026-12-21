#pragma once

/*
 * TailscaleConnect — saisie de texte depuis le clavier d'un téléphone.
 *
 * La page web envoie ce qu'on tape au clavier tactile sous forme {"type":"text","text":"…"}.
 * Les hôtes macOS et Windows de TailRemote savent le taper ; l'hôte Linux l'ignorait.
 * TailscaleConnect le tape par un second clavier virtuel Wayland dont la table de touches est générée
 * pour le texte à saisir (méthode de wtype) : n'importe quel caractère passe, quelle que soit
 * la disposition du clavier du PC, sans toucher au clavier virtuel principal.
 */

#include <stddef.h>
#include <stdint.h>

/* Tape le texte UTF-8 dans la fenêtre qui a le focus. Renvoie 0, ou -1 si Wayland est indisponible. */
int tsconnect_saisir_texte(const char *utf8);

/* Ferme la connexion Wayland du clavier de texte (arrêt de l'hôte). */
void tsconnect_texte_fermer(void);

/*
 * Exposé pour les tests : décode jusqu'à `max` caractères de `utf8` (contrôles ignorés sauf
 * \n et \t). Renvoie le nombre de points de code écrits dans `cps`.
 */
size_t tsconnect_texte_decoder(const char *utf8, uint32_t *cps, size_t max);

/*
 * Exposé pour les tests : table XKB où la touche i (code XKB 9 + i) produit le caractère
 * `symboles[i]`. Renvoie la longueur écrite, ou 0 si `cap` est trop petit.
 */
size_t tsconnect_texte_table(const uint32_t *symboles, size_t n, char *out, size_t cap);
