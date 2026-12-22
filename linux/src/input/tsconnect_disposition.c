#include "tsconnect_disposition.h"

#include <dlfcn.h>
#include <string.h>

typedef uint32_t (*fn_utf32_t)(struct xkb_state *, uint32_t);

enum { MAJ = 42, ALTGR = 100 };

/* Touches d'écriture seulement : ni pavé numérique, ni touches de fonction. */
static bool touche_d_ecriture(uint32_t t) {
    return (t >= 2 && t <= 13) || (t >= 16 && t <= 27) || (t >= 30 && t <= 41) || (t >= 43 && t <= 53) ||
           t == 57 || t == 86;
}

void tsconnect_disposition_relever(const tr_xkb_t *x, tsconnect_disposition_t *d) {
    d->n = 0;
    if (!x || !x->api.loaded || !x->keymap) return;
    fn_utf32_t utf32 = NULL;
    *(void **)&utf32 = dlsym(x->api.dl_handle, "xkb_state_key_get_utf32");
    if (!utf32) return;
    /* Du plus simple au plus composé : la première façon d'écrire un caractère est gardée. */
    for (int c = 0; c < 4; ++c) {
        struct xkb_state *s = x->api.state_new(x->keymap);
        if (!s) return;
        (void)x->api.state_update_mask(s, 0, 0, 0, 0, 0, x->active_group);
        if (c & 1) (void)x->api.state_update_key(s, MAJ + 8, TR_XKB_KEY_DOWN);
        if (c & 2) (void)x->api.state_update_key(s, ALTGR + 8, TR_XKB_KEY_DOWN);
        uint32_t masque = x->api.state_serialize_mods(s, TR_XKB_STATE_MODS_DEPRESSED);
        bool utile = c == 0 || masque != 0;
        for (uint32_t t = 1; utile && t < 90 && d->n < TSCONNECT_DISPOSITION_MAX; ++t) {
            if (!touche_d_ecriture(t)) continue;
            uint32_t u = utf32(s, t + 8);
            if (u < 0x20) continue;      /* touche morte ou muette */
            d->e[d->n].utf32 = u;
            d->e[d->n++].frappe = (tsconnect_frappe_t){ (uint8_t)t, masque };
        }
        x->api.state_unref(s);
    }
}

bool tsconnect_disposition_chercher(const tsconnect_disposition_t *d, uint32_t c, tsconnect_frappe_t *f) {
    if (!d || !f || d->n == 0) return false;
    if (c == '\n' || c == '\t') {
        *f = (tsconnect_frappe_t){ c == '\n' ? 28 : 15, 0 };
        return true;
    }
    for (int i = 0; i < d->n; ++i) {
        if (d->e[i].utf32 != c) continue;
        *f = d->e[i].frappe;
        return true;
    }
    return false;
}
