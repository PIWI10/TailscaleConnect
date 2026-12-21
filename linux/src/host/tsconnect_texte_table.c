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

size_t tsconnect_texte_table(const uint32_t *symboles, size_t n, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    size_t pos = 0;
#define AJOUTE(...) do { \
        int k_ = snprintf(out + pos, cap - pos, __VA_ARGS__); \
        if (k_ < 0 || (size_t)k_ >= cap - pos) return 0; \
        pos += (size_t)k_; \
    } while (0)
    AJOUTE("xkb_keymap {\nxkb_keycodes \"tailscaleconnect\" {\nminimum = 8;\nmaximum = %zu;\n", n + 9);
    for (size_t i = 0; i < n; ++i) AJOUTE("<L%zu> = %zu;\n", i, i + 9);
    AJOUTE("};\nxkb_types \"tailscaleconnect\" { include \"complete\" };\n"
           "xkb_compatibility \"tailscaleconnect\" { include \"complete\" };\n"
           "xkb_symbols \"tailscaleconnect\" {\n");
    for (size_t i = 0; i < n; ++i) {
        char nom[16];
        nom_symbole(symboles[i], nom, sizeof(nom));
        AJOUTE("key <L%zu> { [ %s ] };\n", i, nom);
    }
    AJOUTE("};\n};\n");
#undef AJOUTE
    return pos;
}
