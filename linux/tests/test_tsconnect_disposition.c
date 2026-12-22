/* TailscaleConnect : trouver la touche d'un caractère dans la disposition du PC (AZERTY, QWERTY).
 * Chaque frappe trouvée est rejouée dans xkbcommon : elle doit redonner le caractère demandé. */
#include "input/tsconnect_disposition.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int echecs = 0;
#define VERIFIE(c, ...) do { if (!(c)) { fprintf(stderr, "ÉCHEC : " __VA_ARGS__); fputc('\n', stderr); echecs++; } } while (0)

typedef uint32_t (*fn_t)(struct xkb_state *, uint32_t);

static bool charger(tr_xkb_t *x, const char *disposition) {
    char texte[512];
    snprintf(texte, sizeof(texte), "xkb_keymap { xkb_keycodes { include \"evdev\" }; xkb_types { include \"complete\" };"
             " xkb_compat { include \"complete\" }; xkb_symbols { include \"pc+%s\" }; };", disposition);
    tr_xkb_init(x);
    return tr_xkb_load_keymap(x, texte, strlen(texte), NULL) == 1;
}

static uint32_t rejouer(tr_xkb_t *x, tsconnect_frappe_t f) {
    fn_t fn = NULL;
    *(void **)&fn = dlsym(x->api.dl_handle, "xkb_state_key_get_utf32");
    struct xkb_state *s = x->api.state_new(x->keymap);
    (void)x->api.state_update_mask(s, f.modificateurs, 0, 0, 0, 0, x->active_group);
    uint32_t r = fn(s, f.touche + 8u);
    x->api.state_unref(s);
    return r;
}

int main(void) {
    tr_xkb_t x;
    static tsconnect_disposition_t d;
    tsconnect_frappe_t f;
    if (!charger(&x, "fr")) {
        puts("test_tsconnect_disposition : xkbcommon ou ses dispositions absents, sauté");
        return 0;
    }
    tsconnect_disposition_relever(&x, &d);
    static const uint32_t DIRECTS[] = U"abcxyzABCXYZ0123456789 éèçàù€@#{}[]|\\~`^$*,;:!?./+-=_()'\"&<>%§";
    for (size_t i = 0; DIRECTS[i]; ++i) {
        bool vu = tsconnect_disposition_chercher(&d, DIRECTS[i], &f);
        VERIFIE(vu && rejouer(&x, f) == DIRECTS[i], "fr : U+%04X", (unsigned)DIRECTS[i]);
    }
    static const uint32_t ABSENTS[] = U"âêîôûÊëïÉÀœñ😀日";
    for (size_t i = 0; ABSENTS[i]; ++i) {
        VERIFIE(!tsconnect_disposition_chercher(&d, ABSENTS[i], &f), "fr : U+%04X n'est pas sur une seule touche", (unsigned)ABSENTS[i]);
    }
    VERIFIE(tsconnect_disposition_chercher(&d, 'a', &f) && f.touche == 16, "a doit être la touche Q d'un QWERTY");
    VERIFIE(tsconnect_disposition_chercher(&d, '\n', &f) && f.touche == 28, "Entrée");
    VERIFIE(tsconnect_disposition_chercher(&d, 0x1F600, &f) == false, "un emoji n'est pas sur le clavier");
    tr_xkb_destroy(&x);

    if (charger(&x, "us")) {
        tsconnect_disposition_relever(&x, &d);
        VERIFIE(tsconnect_disposition_chercher(&d, 'a', &f) && f.touche == 30, "us : a");
        VERIFIE(tsconnect_disposition_chercher(&d, 0xE9, &f) == false, "us : é n'y est pas");
        tr_xkb_destroy(&x);
    }
    if (echecs) return 1;
    puts("test_tsconnect_disposition : ok");
    return 0;
}
