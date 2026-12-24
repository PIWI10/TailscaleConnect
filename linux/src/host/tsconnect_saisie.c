#include "tsconnect_saisie.h"

#include "input/tsconnect_disposition.h"
#include "tsconnect_chromium.h"
#include "tr_input_wayland_internal.h"
#include "tsconnect_texte.h"

#define MAX_TEXTE 4096    /* caractères par message (la page en envoie au plus 1024) */

static size_t en_utf8(uint32_t c, char *o) {
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) {
        o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 0x3F));
    o[2] = (char)(0x80 | (c >> 6 & 0x3F)); o[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

/* Verrou tenu. Remet les modificateurs tels que l'hôte les croit, et attend que le compositeur ait tout lu. */
static void rendre_clavier(struct tr_input *in) {
    zwp_virtual_keyboard_v1_modifiers(in->vkbd, in->mods_depressed, in->mods_latched, in->mods_locked, in->active_group);
    wl_display_roundtrip(in->display);
}

static void frapper(struct tr_input *in, const tsconnect_frappe_t *f, uint32_t modificateurs) {
    zwp_virtual_keyboard_v1_modifiers(in->vkbd, modificateurs, 0, 0, in->active_group);
    zwp_virtual_keyboard_v1_key(in->vkbd, tr_input_now_ms(), f->touche, WL_KEYBOARD_KEY_STATE_PRESSED);
    zwp_virtual_keyboard_v1_key(in->vkbd, tr_input_now_ms(), f->touche, WL_KEYBOARD_KEY_STATE_RELEASED);
}

/* Saisie Unicode de Chromium : Ctrl+Maj+U, le numéro du caractère, Espace. Faux si la disposition n'a pas ces lettres. */
static bool saisie_unicode(struct tr_input *in, const tsconnect_disposition_t *d, uint32_t c) {
    enum { MAJ = 1, CTRL = 4 };      /* modificateurs réels de X, les mêmes partout */
    char hex[12];
    snprintf(hex, sizeof(hex), "%x ", c);
    tsconnect_frappe_t u, f[sizeof(hex)];
    if (!tsconnect_disposition_chercher(d, 'u', &u)) return false;
    size_t n = strlen(hex);
    for (size_t i = 0; i < n; ++i) if (!tsconnect_disposition_chercher(d, (unsigned char)hex[i], &f[i])) return false;
    frapper(in, &u, MAJ | CTRL);
    for (size_t i = 0; i < n; ++i) frapper(in, &f[i], f[i].modificateurs);
    return true;
}

int tsconnect_saisie(tr_input_t *in, const char *utf8) {
    if (!in || !utf8 || !utf8[0]) return 0;
    uint32_t *c = malloc(sizeof(uint32_t) * MAX_TEXTE);
    char *reste = malloc(4 * MAX_TEXTE + 1);
    if (!c || !reste) {
        free(c);
        free(reste);
        return -1;
    }
    size_t n = tsconnect_texte_decoder(utf8, c, MAX_TEXTE);
    int rc = 0;
    pthread_mutex_lock(&in->lock);
    tr_input_sync_events_locked(in, false, true);      /* disposition active du moment */
    if (!in->vkbd && tr_input_portal_is_active(&in->portal)) {      /* GNOME, KDE et X11 : par symbole, la disposition suit */
        tr_input_portal_text(&in->portal, utf8);
        pthread_mutex_unlock(&in->lock);
        free(c);
        free(reste);
        return 0;
    }
    bool clavier = in->vkbd && in->display;
    tsconnect_disposition_t d = { 0 };
    if (clavier) tsconnect_disposition_relever(&in->xkb, &d);
    bool touche_au_clavier = false;
    int chromium = -1;      /* pas encore demandé */
    for (size_t i = 0; i < n;) {
        tsconnect_frappe_t f;
        if (tsconnect_disposition_chercher(&d, c[i], &f)) {
            /* Verr. maj. du PC mis de côté : la casse vient du téléphone. */
            frapper(in, &f, f.modificateurs);
            touche_au_clavier = true;
            if (++i % 32 == 0) wl_display_roundtrip(in->display);
            continue;
        }
        /* Emoji et autres caractères au-delà de 16 bits : Chromium les couperait. */
        if (c[i] > 0xFFFF && clavier && chromium < 0) chromium = tsconnect_fenetre_chromium();
        if (c[i] > 0xFFFF && chromium == 1 && saisie_unicode(in, &d, c[i])) {
            touche_au_clavier = true;
            ++i;
            continue;
        }
        /* Suite de caractères absents de la disposition : l'autre clavier, une fois celui-ci entièrement lu. */
        size_t l = 0;
        do l += en_utf8(c[i++], reste + l); while (i < n && !(chromium == 1 && c[i] > 0xFFFF) && !tsconnect_disposition_chercher(&d, c[i], &f));
        reste[l] = '\0';
        if (touche_au_clavier) rendre_clavier(in);
        touche_au_clavier = false;
        if (tsconnect_saisir_texte(reste) != 0) rc = -1;
    }
    if (touche_au_clavier) rendre_clavier(in);
    pthread_mutex_unlock(&in->lock);
    free(c);
    free(reste);
    return rc;
}

int tsconnect_raccourci(tr_input_t *in, const char *lettre) {
    uint32_t c;
    if (!in || !lettre || tsconnect_texte_decoder(lettre, &c, 1) != 1) return -1;
    int rc = -1;
    pthread_mutex_lock(&in->lock);
    tr_input_sync_events_locked(in, false, true);
    if (!in->vkbd && tr_input_portal_is_active(&in->portal)) {      /* Ctrl est déjà enfoncé : le symbole suffit */
        tsconnect_portail_raccourci(&in->portal, c);
        pthread_mutex_unlock(&in->lock);
        return 0;
    }
    tsconnect_disposition_t d = { 0 };
    tsconnect_frappe_t f;
    if (in->vkbd && in->display) tsconnect_disposition_relever(&in->xkb, &d);
    if (tsconnect_disposition_chercher(&d, c, &f)) {
        zwp_virtual_keyboard_v1_modifiers(in->vkbd, in->mods_depressed | f.modificateurs, in->mods_latched,
                                          in->mods_locked, in->active_group);
        zwp_virtual_keyboard_v1_key(in->vkbd, tr_input_now_ms(), f.touche, WL_KEYBOARD_KEY_STATE_PRESSED);
        zwp_virtual_keyboard_v1_key(in->vkbd, tr_input_now_ms(), f.touche, WL_KEYBOARD_KEY_STATE_RELEASED);
        rendre_clavier(in);
        rc = 0;
    }
    pthread_mutex_unlock(&in->lock);
    return rc;
}
