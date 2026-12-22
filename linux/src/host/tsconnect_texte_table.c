/*
 * TailscaleConnect — partie sans Wayland de la saisie de texte : décodage UTF-8 et table XKB.
 * Testée seule par tests/test_tsconnect_texte.c.
 */
#include "tsconnect_texte.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

size_t tsconnect_texte_decoder(const char *utf8, uint32_t *cps, size_t max) {
    if (!utf8 || !cps) return 0;
    const unsigned char *p = (const unsigned char *)utf8;
    size_t n = 0;
    while (*p && n < max) {
        uint32_t cp;
        int suite;
        if (*p < 0x80) { cp = *p; suite = 0; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; suite = 1; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; suite = 2; }
        else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; suite = 3; }
        else { p++; continue; }                       /* octet invalide : ignoré */
        p++;
        bool ok = true;
        for (int i = 0; i < suite; ++i) {
            if ((*p & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (*p & 0x3F);
            p++;
        }
        if (!ok || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) continue;
        if (cp == '\r') continue;                     /* \r\n -> une seule Entrée */
        if (cp < 0x20 && cp != '\n' && cp != '\t') continue;
        if (cp == 0x7F) continue;
        cps[n++] = cp;
    }
    return n;
}

static void nom_symbole(uint32_t cp, char *out, size_t cap) {
    if (cp == '\n') snprintf(out, cap, "Return");
    else if (cp == '\t') snprintf(out, cap, "Tab");
    else snprintf(out, cap, "U%04X", (unsigned)cp);
}

/* Touches d'écriture : code evdev et nom XKB. */
static const struct { uint8_t code; char nom[5]; } TOUCHES[TSCONNECT_TEXTE_LOT] = {
    {16,"AD01"}, {17,"AD02"}, {18,"AD03"}, {19,"AD04"}, {20,"AD05"}, {21,"AD06"}, {22,"AD07"}, {23,"AD08"},
    {24,"AD09"}, {25,"AD10"}, {30,"AC01"}, {31,"AC02"}, {32,"AC03"}, {33,"AC04"}, {34,"AC05"}, {35,"AC06"},
    {36,"AC07"}, {37,"AC08"}, {38,"AC09"}, {44,"AB01"}, {45,"AB02"}, {46,"AB03"}, {47,"AB04"}, {48,"AB05"},
    {49,"AB06"}, {50,"AB07"}, { 2,"AE01"}, { 3,"AE02"}, { 4,"AE03"}, { 5,"AE04"}, { 6,"AE05"}, { 7,"AE06"},
    { 8,"AE07"}, { 9,"AE08"}, {10,"AE09"}, {11,"AE10"}, {12,"AE11"}, {13,"AE12"}, {26,"AD11"}, {27,"AD12"},
    {39,"AC10"}, {40,"AC11"}, {41,"TLDE"}, {43,"BKSL"}, {51,"AB08"}, {52,"AB09"}, {53,"AB10"},
};

uint32_t tsconnect_texte_touche(size_t i) { return i < TSCONNECT_TEXTE_LOT ? TOUCHES[i].code : 0; }
static const char *nom_touche(size_t i) { return TOUCHES[i].nom; }

size_t tsconnect_texte_table(const uint32_t *symboles, size_t n, char *out, size_t cap) {
    if (!out || cap == 0 || n > TSCONNECT_TEXTE_LOT) return 0;
    size_t pos = 0;
#define AJOUTE(...) do { \
        int k_ = snprintf(out + pos, cap - pos, __VA_ARGS__); \
        if (k_ < 0 || (size_t)k_ >= cap - pos) return 0; \
        pos += (size_t)k_; \
    } while (0)
    /* Un clavier complet dont on ne change que les touches utiles : Xwayland rejette une table réduite à quelques
     * touches et se rabat sur un clavier américain. */
    AJOUTE("xkb_keymap {\nxkb_keycodes \"tailscaleconnect\" { include \"evdev\" };\n"
           "xkb_types \"tailscaleconnect\" { include \"complete\" };\n"
           "xkb_compatibility \"tailscaleconnect\" { include \"complete\" };\n"
           "xkb_symbols \"" TSCONNECT_TEXTE_MARQUE "\" {\ninclude \"pc+us\"\n");
    for (size_t i = 0; i < n; ++i) {
        char nom[16];
        nom_symbole(symboles[i], nom, sizeof(nom));
        AJOUTE("replace key <%s> { type = \"ONE_LEVEL\", [ %s ] };\n", nom_touche(i), nom);
    }
    AJOUTE("};\n};\n");
#undef AJOUTE
    return pos;
}
