/* TailscaleConnect : quelle touche (et quels modificateurs) donne ce caractère dans la disposition du PC ?
 * Sert à taper le texte du téléphone comme un vrai clavier, sans changer de table de touches : les méthodes de
 * saisie (fcitx5) et les applis X11 suivent mal, ou pas du tout, une table qui change à chaque mot. */
#pragma once

#include "tr_input_xkb.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t touche;         /* code evdev ; 0 : rien */
    uint32_t modificateurs; /* masque XKB à annoncer */
} tsconnect_frappe_t;

#define TSCONNECT_DISPOSITION_MAX 256

typedef struct {
    int n;
    struct {
        uint32_t utf32;
        tsconnect_frappe_t frappe;
    } e[TSCONNECT_DISPOSITION_MAX];
} tsconnect_disposition_t;

/* Relève les touches d'écriture de la disposition active (rapide : refait à chaque message, jamais périmé). */
void tsconnect_disposition_relever(const tr_xkb_t *xkb, tsconnect_disposition_t *d);

/* Faux si la disposition n'a pas ce caractère sur une seule touche. Pas de touches mortes (« ^ » puis « e ») : les
 * composer dépend de l'appli, et certaines perdent la lettre. */
bool tsconnect_disposition_chercher(const tsconnect_disposition_t *d, uint32_t caractere, tsconnect_frappe_t *frappe);
