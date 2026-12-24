/* TailscaleConnect : bureaux X11 (Linux Mint / Cinnamon, Xfce, MATE…), que TailRemote ne prend pas en charge.
 * Capture par XShm et XDamage, saisie par XTest branchée sur la même prise que GNOME et KDE (tr_portal_input_ops_t).
 * Chaque objet ouvre sa propre connexion au serveur X : rien n'est partagé entre les fils. */
#pragma once

#include "capture/tr_portal_session.h"
#include "tr_capture.h"

#include <stdbool.h>
#include <stddef.h>

/* Vrai si le bureau est en X11 : pas de Wayland, et un serveur X qui répond avec XTest et une image 32 bits.
 * Faux sous Wayland même si Xwayland tourne. Un « oui » est retenu. */
bool tsconnect_x11_session(void);

int tsconnect_x11_ecrans(tr_display_t *out, int max);

typedef struct tsconnect_x11_capture tsconnect_x11_capture_t;
tsconnect_x11_capture_t *tsconnect_x11_capture_creer(const char *ecran, int ips, bool curseur, tr_frame_cb image, void *contexte);
void tsconnect_x11_capture_detruire(tsconnect_x11_capture_t *c);
void tsconnect_x11_capture_cadence(tsconnect_x11_capture_t *c, int ips);
void tsconnect_x11_capture_curseur(tsconnect_x11_capture_t *c, bool visible);
void tsconnect_x11_capture_redemander(tsconnect_x11_capture_t *c);

typedef struct tsconnect_x11_saisie tsconnect_x11_saisie_t;
tsconnect_x11_saisie_t *tsconnect_x11_saisie_creer(const char *ecran);
void tsconnect_x11_saisie_viser(tsconnect_x11_saisie_t *s, const char *ecran);
void tsconnect_x11_saisie_detruire(tsconnect_x11_saisie_t *s);
extern const tr_portal_input_ops_t tsconnect_x11_ops;

/* Cadre rouge autour de chaque écran pendant une session, comme les fenêtres rouges de Hyprland. Les clics le traversent. */
void tsconnect_x11_cadre(bool visible);
