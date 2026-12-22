/* TailscaleConnect — saisie de texte : décodage UTF-8 et table XKB générée. */
#include "tsconnect_texte.h"

#include <stdio.h>
#include <string.h>

static int echecs = 0;

#define VERIFIE(cond, ...) do { if (!(cond)) { fprintf(stderr, "ÉCHEC : " __VA_ARGS__); fputc('\n', stderr); echecs++; } } while (0)

int main(void) {
    uint32_t cps[64];

    size_t n = tsconnect_texte_decoder("Été ça 😀", cps, 64);
    VERIFIE(n == 8, "« Été ça 😀 » : %zu caractères au lieu de 8", n);
    VERIFIE(cps[0] == 0xC9 && cps[1] == 0x74 && cps[2] == 0xE9, "accents mal décodés");
    VERIFIE(cps[4] == 0xE7, "ç mal décodé");
    VERIFIE(cps[7] == 0x1F600, "emoji mal décodé (%x)", (unsigned)cps[7]);

    n = tsconnect_texte_decoder("a\r\nb\tc\x01\x7f", cps, 64);
    VERIFIE(n == 5 && cps[1] == '\n' && cps[3] == '\t', "\\r\\n, \\t ou contrôles mal traités (%zu)", n);

    n = tsconnect_texte_decoder("ab\xff\xc3", cps, 64);   /* octets invalides ou coupés */
    VERIFIE(n == 2, "octets invalides non ignorés (%zu)", n);

    n = tsconnect_texte_decoder("abcdef", cps, 3);
    VERIFIE(n == 3, "limite non respectée (%zu)", n);

    uint32_t sym[] = { 'a', 0xE9, '\n', 0x1F600 };
    char table[2048];
    size_t len = tsconnect_texte_table(sym, 4, table, sizeof(table));
    VERIFIE(len > 0 && len == strlen(table), "table vide ou longueur fausse");
    VERIFIE(strstr(table, TSCONNECT_TEXTE_MARQUE) != NULL, "marque absente : l'hôte prendrait cette table pour celle du PC");
    VERIFIE(strstr(table, "include \"pc+us\"") != NULL, "clavier incomplet : refusé par Xwayland");
    VERIFIE(strstr(table, "replace key <AD01> { type = \"ONE_LEVEL\", [ U0061 ] };") != NULL, "symbole de « a » faux");
    VERIFIE(strstr(table, "<AD02> { type = \"ONE_LEVEL\", [ U00E9 ] };") != NULL, "symbole de « é » faux");
    VERIFIE(strstr(table, "<AD03> { type = \"ONE_LEVEL\", [ Return ] };") != NULL, "Entrée absente");
    VERIFIE(strstr(table, "<AD04> { type = \"ONE_LEVEL\", [ U1F600 ] };") != NULL, "symbole de l'emoji faux");
    VERIFIE(tsconnect_texte_touche(0) == 16 && tsconnect_texte_touche(3) == 19, "codes de touches faux");
    /* Que des touches d'écriture, toutes différentes : jamais Échap, Retour arrière, Tab, Entrée ou Ctrl. */
    for (size_t i = 0; i < TSCONNECT_TEXTE_LOT; ++i) {
        uint32_t t = tsconnect_texte_touche(i);
        VERIFIE(t != 0 && t != 1 && t != 14 && t != 15 && t != 28 && t != 29 && t != 42 && t != 54, "touche spéciale : %u", t);
        for (size_t j = 0; j < i; ++j) VERIFIE(tsconnect_texte_touche(j) != t, "touche %u en double", t);
    }
    uint32_t trop[TSCONNECT_TEXTE_LOT + 1] = { 0 };
    static char grande[8192];
    for (size_t i = 0; i <= TSCONNECT_TEXTE_LOT; ++i) trop[i] = 0x1F600 + (uint32_t)i;
    size_t pleine = tsconnect_texte_table(trop, TSCONNECT_TEXTE_LOT, grande, 512 + TSCONNECT_TEXTE_LOT * 64);
    VERIFIE(pleine > 0, "table pleine : tampon de tsconnect_texte.c trop petit");
    VERIFIE(tsconnect_texte_table(trop, TSCONNECT_TEXTE_LOT + 1, grande, sizeof(grande)) == 0, "lot trop grand accepté");
    VERIFIE(tsconnect_texte_table(sym, 4, table, 64) == 0, "dépassement de tampon non détecté");

    if (echecs) return 1;
    puts("test_tsconnect_texte : ok");
    return 0;
}
