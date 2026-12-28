/*
 * TailscaleConnect — saisie de texte par un second clavier virtuel Wayland (voir tsconnect_texte.h).
 *
 * Pour chaque lot d'au plus LOT caractères distincts : une connexion et un clavier neufs, une table XKB où la
 * touche i produit le i-ème caractère, puis les touches dans l'ordre du texte, et on ferme.
 */
#include "tsconnect_texte.h"
#include "tsc_langue.h"

#include "virtual-keyboard-unstable-v1-client-protocol.h"

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#define LOT        TSCONNECT_TEXTE_LOT
/* Une appli X11 relit la table quand elle traite la touche, pas quand elle la reçoit : trop tôt remplacée, « œ »
 * devient la lettre de la même touche dans la disposition du PC. Ces délais ne touchent que ces rares caractères. */
#define DELAI_AVANT_MS 15
#define DELAI_APRES_MS 45

#define MAX_TEXTE  4096    /* caractères par message (la page en envoie au plus 1024) */

static struct {
    pthread_mutex_t mu;
    struct wl_display *display;
    struct wl_seat *seat;
    struct zwp_virtual_keyboard_manager_v1 *manager;
    struct zwp_virtual_keyboard_v1 *clavier;
} T = { .mu = PTHREAD_MUTEX_INITIALIZER };

static void registre_global(void *data, struct wl_registry *reg, uint32_t nom, const char *iface, uint32_t version) {
    (void)data;
    (void)version;
    if (strcmp(iface, wl_seat_interface.name) == 0 && !T.seat) {
        T.seat = wl_registry_bind(reg, nom, &wl_seat_interface, 1);
    } else if (strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name) == 0 && !T.manager) {
        T.manager = wl_registry_bind(reg, nom, &zwp_virtual_keyboard_manager_v1_interface, 1);
    }
}

static void registre_retrait(void *data, struct wl_registry *reg, uint32_t nom) {
    (void)data;
    (void)reg;
    (void)nom;
}

static const struct wl_registry_listener ECOUTE_REGISTRE = { registre_global, registre_retrait };

/* Verrou tenu. */
static void fermer(void) {
    if (T.clavier) zwp_virtual_keyboard_v1_destroy(T.clavier);
    if (T.manager) zwp_virtual_keyboard_manager_v1_destroy(T.manager);
    if (T.seat) wl_seat_destroy(T.seat);
    if (T.display) wl_display_disconnect(T.display);
    T.clavier = NULL;
    T.manager = NULL;
    T.seat = NULL;
    T.display = NULL;
}

/* Verrou tenu. */
static bool ouvrir(void) {
    if (T.display && wl_display_get_error(T.display) == 0 && T.clavier) return true;
    fermer();
    T.display = wl_display_connect(NULL);
    if (!T.display) return false;
    struct wl_registry *reg = wl_display_get_registry(T.display);
    wl_registry_add_listener(reg, &ECOUTE_REGISTRE, NULL);
    wl_display_roundtrip(T.display);
    wl_registry_destroy(reg);
    if (!T.seat || !T.manager) {
        fprintf(stderr, "%s", tsc_t("[tailscaleconnect] typing text: no Wayland virtual keyboard\n", "[tailscaleconnect] saisie de texte : clavier virtuel Wayland indisponible\n"));
        fermer();
        return false;
    }
    T.clavier = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(T.manager, T.seat);
    return T.clavier != NULL;
}

static void patienter(int ms) {
    struct timespec t = { .tv_nsec = ms * 1000000L };
    nanosleep(&t, NULL);
}

static uint32_t maintenant_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

/* Verrou tenu. Envoie la table du lot au clavier virtuel. */
static bool envoyer_table(const uint32_t *symboles, size_t n) {
    size_t cap = 512 + n * 64;
    char *table = malloc(cap);
    if (!table) return false;
    size_t len = tsconnect_texte_table(symboles, n, table, cap);
    if (len == 0) {
        free(table);
        return false;
    }
    int fd = memfd_create("tailscaleconnect-texte", MFD_CLOEXEC);
    bool ok = fd >= 0;
    size_t ecrit = 0;
    while (ok && ecrit < len + 1) {   /* NUL final compris, comme l'attend le protocole */
        ssize_t r = write(fd, table + ecrit, len + 1 - ecrit);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) ok = false;
        else ecrit += (size_t)r;
    }
    if (ok) zwp_virtual_keyboard_v1_keymap(T.clavier, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t)(len + 1));
    if (fd >= 0) close(fd);
    free(table);
    return ok;
}

int tsconnect_saisir_texte(const char *utf8) {
    if (!utf8 || !utf8[0]) return 0;
    uint32_t *cps = malloc(sizeof(uint32_t) * MAX_TEXTE);
    if (!cps) return -1;
    size_t n = tsconnect_texte_decoder(utf8, cps, MAX_TEXTE);
    int rc = 0;
    pthread_mutex_lock(&T.mu);
    size_t debut = 0;
    while (debut < n) {
        if (!ouvrir()) {
            rc = -1;
            goto fin;
        }
        /* Lot : on avance tant que le nombre de caractères distincts reste <= LOT. */
        uint32_t symboles[LOT];
        size_t nb = 0, fin_lot = debut;
        while (fin_lot < n) {
            size_t k = 0;
            while (k < nb && symboles[k] != cps[fin_lot]) k++;
            if (k == nb) {
                if (nb == LOT) break;
                symboles[nb++] = cps[fin_lot];
            }
            fin_lot++;
        }
        if (!envoyer_table(symboles, nb)) {
            rc = -1;
            goto fin;
        }
        zwp_virtual_keyboard_v1_modifiers(T.clavier, 0, 0, 0, 0);
        wl_display_roundtrip(T.display);   /* le compositeur applique la table avant les touches */
        patienter(DELAI_AVANT_MS);
        for (size_t i = debut; i < fin_lot; ++i) {
            size_t k = 0;
            while (symboles[k] != cps[i]) k++;
            uint32_t touche = tsconnect_texte_touche(k);
            zwp_virtual_keyboard_v1_key(T.clavier, maintenant_ms(), touche, WL_KEYBOARD_KEY_STATE_PRESSED);
            zwp_virtual_keyboard_v1_key(T.clavier, maintenant_ms(), touche, WL_KEYBOARD_KEY_STATE_RELEASED);
            if ((i - debut) % 32 == 31) wl_display_flush(T.display);
        }
        wl_display_roundtrip(T.display);
        patienter(DELAI_APRES_MS);
        fermer();
        debut = fin_lot;
    }
fin:
    fermer();
    pthread_mutex_unlock(&T.mu);
    free(cps);
    return rc;
}
