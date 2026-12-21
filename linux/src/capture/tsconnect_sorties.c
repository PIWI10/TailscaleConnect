/*
 * TailscaleConnect — liste des écrans sans Hyprland (sway, river et autres compositeurs wlroots).
 *
 * TailRemote demande la liste des écrans à `hyprctl monitors`. Ailleurs, on la lit directement dans
 * les annonces Wayland des écrans (wl_output v4 : nom, description, position, mode, échelle). La
 * capture (wlr-screencopy) et l'injection (claviers et pointeurs virtuels) sont déjà génériques.
 */
#include "tsconnect_sorties.h"

#include <stdio.h>
#include <string.h>
#include <wayland-client.h>

#define MAX_SORTIES 16

typedef struct {
    struct wl_output *sortie;
    tr_display_t affichage;
    bool mode_courant;
} sortie_t;

typedef struct {
    sortie_t sorties[MAX_SORTIES];
    int n;
} etat_t;

static void sortie_geometrie(void *data, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
                             int32_t sub, const char *marque, const char *modele, int32_t transform) {
    (void)o; (void)pw; (void)ph; (void)sub; (void)transform;
    sortie_t *s = data;
    s->affichage.x = x;
    s->affichage.y = y;
    if (!s->affichage.name[0] && modele && modele[0]) {
        snprintf(s->affichage.name, sizeof(s->affichage.name), "%s%s%s",
                 marque && marque[0] ? marque : "", marque && marque[0] ? " " : "", modele);
    }
}

static void sortie_mode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t mhz) {
    (void)o;
    sortie_t *s = data;
    if (!(flags & WL_OUTPUT_MODE_CURRENT)) return;
    s->affichage.width = w;
    s->affichage.height = h;
    s->affichage.refresh_hz = (mhz + 500) / 1000;
    s->mode_courant = true;
}

static void sortie_fin(void *data, struct wl_output *o) { (void)data; (void)o; }

static void sortie_echelle(void *data, struct wl_output *o, int32_t facteur) {
    (void)o;
    sortie_t *s = data;
    s->affichage.scale = facteur > 0 ? (float)facteur : 1.0f;
}

static void sortie_nom(void *data, struct wl_output *o, const char *nom) {
    (void)o;
    sortie_t *s = data;
    snprintf(s->affichage.id, sizeof(s->affichage.id), "%s", nom ? nom : "");
}

static void sortie_description(void *data, struct wl_output *o, const char *desc) {
    (void)o;
    sortie_t *s = data;
    if (desc && desc[0]) snprintf(s->affichage.name, sizeof(s->affichage.name), "%s", desc);
}

static const struct wl_output_listener ECOUTE_SORTIE = {
    .geometry = sortie_geometrie,
    .mode = sortie_mode,
    .done = sortie_fin,
    .scale = sortie_echelle,
    .name = sortie_nom,
    .description = sortie_description,
};

static void registre_global(void *data, struct wl_registry *reg, uint32_t nom, const char *iface, uint32_t version) {
    etat_t *e = data;
    if (strcmp(iface, wl_output_interface.name) != 0 || e->n >= MAX_SORTIES) return;
    sortie_t *s = &e->sorties[e->n++];
    memset(s, 0, sizeof(*s));
    s->affichage.scale = 1.0f;
    s->sortie = wl_registry_bind(reg, nom, &wl_output_interface, version < 4 ? version : 4);
    wl_output_add_listener(s->sortie, &ECOUTE_SORTIE, s);
}

static void registre_retrait(void *data, struct wl_registry *reg, uint32_t nom) { (void)data; (void)reg; (void)nom; }

static const struct wl_registry_listener ECOUTE_REGISTRE = { registre_global, registre_retrait };

int tsconnect_lister_sorties_wayland(tr_display_t *out, int max_out) {
    if (!out || max_out <= 0) return -1;
    struct wl_display *d = wl_display_connect(NULL);
    if (!d) return -1;
    etat_t e;
    memset(&e, 0, sizeof(e));
    struct wl_registry *reg = wl_display_get_registry(d);
    wl_registry_add_listener(reg, &ECOUTE_REGISTRE, &e);
    wl_display_roundtrip(d);   /* annonces des globaux */
    wl_display_roundtrip(d);   /* événements de chaque écran */

    int n = 0;
    for (int i = 0; i < e.n && n < max_out; ++i) {
        sortie_t *s = &e.sorties[i];
        if (s->affichage.id[0] && s->mode_courant && s->affichage.width > 0 && s->affichage.height > 0) {
            /* Copie locale : écrire name depuis id dans la même structure déclenche -Wrestrict
             * (faux positif de GCC en Debug + sanitizers, mais -Werror en fait une erreur). */
            tr_display_t a = s->affichage;
            if (!a.name[0]) snprintf(a.name, sizeof(a.name), "%s", s->affichage.id);
            a.headless = strncmp(a.id, "HEADLESS", 8) == 0;
            out[n++] = a;
        }
        if (s->sortie) wl_output_release(s->sortie);
    }
    if (n > 0) out[0].primary = true;   /* sans compositeur interrogeable : le premier écran annoncé */
    wl_registry_destroy(reg);
    wl_display_disconnect(d);
    return n;
}
