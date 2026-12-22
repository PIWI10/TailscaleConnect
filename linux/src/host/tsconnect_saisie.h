/* TailscaleConnect : tape le texte reçu du téléphone comme sur le clavier du PC (voir tsconnect_disposition.h), et par
 * tsconnect_texte.h les caractères que sa disposition n'a pas. */
#pragma once

#include "tr_input.h"

/* 0, ou -1 si une partie du texte n'a pas pu être tapée. */
int tsconnect_saisie(tr_input_t *in, const char *utf8);

/* Appuie sur la touche qui porte cette lettre dans la disposition du PC, avec les modificateurs déjà enfoncés :
 * Ctrl+A depuis le clavier du téléphone. */
int tsconnect_raccourci(tr_input_t *in, const char *lettre);
