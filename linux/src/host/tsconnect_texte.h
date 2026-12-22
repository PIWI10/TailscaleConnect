#pragma once

/*
 * TailscaleConnect — saisie de texte depuis le clavier d'un téléphone.
 *
 * La page web envoie ce qu'on tape au clavier tactile sous forme {"type":"text","text":"…"}.
 * Les hôtes macOS et Windows de TailRemote savent le taper ; l'hôte Linux l'ignorait.
 * TailscaleConnect tape avec les touches de la disposition du PC (tsconnect_saisie.c). Ce fichier ne sert
 * qu'aux caractères qu'elle n'a pas (emoji, autres alphabets) : un second clavier virtuel Wayland, neuf à chaque
 * fois, dont la table est faite pour ce texte (méthode de wtype). Neuf, parce qu'une méthode de saisie comme fcitx5
 * garde la première table d'un clavier et ignore les suivantes : chaque mot ressortait avec les lettres du premier.
 */

#include <stddef.h>
#include <stdint.h>

/* Tape ce texte UTF-8 par un clavier virtuel neuf, puis le ferme. Renvoie 0, ou -1 si Wayland est indisponible. */
int tsconnect_saisir_texte(const char *utf8);

/* Nom donné à nos tables : l'hôte reconnaît ainsi la sienne quand le compositeur la lui renvoie. */
#define TSCONNECT_TEXTE_MARQUE "tailscaleconnect_texte"

/* Caractères distincts par table : autant que de touches d'écriture d'un clavier. */
#define TSCONNECT_TEXTE_LOT 47

/* Code evdev de la i-ème touche de la table. Que des touches d'écriture : le code 1 serait Échap pour certaines
 * applis, le 14 Retour arrière, le 29 Ctrl. */
uint32_t tsconnect_texte_touche(size_t i);

/*
 * Exposé pour les tests : décode jusqu'à `max` caractères de `utf8` (contrôles ignorés sauf
 * \n et \t). Renvoie le nombre de points de code écrits dans `cps`.
 */
size_t tsconnect_texte_decoder(const char *utf8, uint32_t *cps, size_t max);

/*
 * Exposé pour les tests : table XKB où la touche tsconnect_texte_touche(i) produit le caractère
 * `symboles[i]` (n <= TSCONNECT_TEXTE_LOT). Renvoie la longueur écrite, ou 0 si `cap` est trop petit.
 */
size_t tsconnect_texte_table(const uint32_t *symboles, size_t n, char *out, size_t cap);
