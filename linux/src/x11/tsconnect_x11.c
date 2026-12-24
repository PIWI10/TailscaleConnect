#include "x11/tsconnect_x11.h"

#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <time.h>

/* Par défaut, une erreur X (fenêtre fermée au mauvais moment…) termine le programme. */
static int ignorer_erreur(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }

static void preparer(void) {
    XInitThreads();
    XSetErrorHandler(ignorer_erreur);
}

static Display *ouvrir(void) {
    static pthread_once_t une_fois = PTHREAD_ONCE_INIT;
    pthread_once(&une_fois, preparer);
    return XOpenDisplay(NULL);
}

static int64_t maintenant_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void dormir_us(int64_t us) {
    if (us <= 0) return;
    struct timespec t = { us / 1000000, (us % 1000000) * 1000 };
    nanosleep(&t, NULL);
}

static bool chercher_session(void) {
    const char *w = getenv("WAYLAND_DISPLAY"), *x = getenv("DISPLAY"), *type = getenv("XDG_SESSION_TYPE");
    if ((w && w[0]) || !x || !x[0] || (type && strcmp(type, "wayland") == 0)) return false;
    Display *d = ouvrir();
    if (!d) return false;
    int a, b, c, e;
    Visual *v = DefaultVisual(d, DefaultScreen(d));
    bool ok = XTestQueryExtension(d, &a, &b, &c, &e) && XShmQueryExtension(d) && XRRQueryExtension(d, &a, &b) &&
            DefaultDepth(d, DefaultScreen(d)) >= 24 && v->red_mask == 0xff0000 && v->green_mask == 0xff00 && v->blue_mask == 0xff;
    XCloseDisplay(d);
    return ok;
}

bool tsconnect_x11_session(void) {
    static atomic_bool oui;      /* un « non » n'est pas retenu : au démarrage, le serveur X peut ne pas être prêt */
    if (!atomic_load(&oui) && chercher_session()) atomic_store(&oui, true);
    return atomic_load(&oui);
}

/* -------------------------------------------------------------------- écrans */

static int cadence_ecran(Display *d, RROutput sortie) {
    int hz = 60;
    XRRScreenResources *r = XRRGetScreenResourcesCurrent(d, DefaultRootWindow(d));
    XRROutputInfo *o = r ? XRRGetOutputInfo(d, r, sortie) : NULL;
    XRRCrtcInfo *c = o && o->crtc ? XRRGetCrtcInfo(d, r, o->crtc) : NULL;
    for (int i = 0; c && i < r->nmode; ++i) {
        const XRRModeInfo *m = &r->modes[i];
        if (m->id == c->mode && m->hTotal && m->vTotal) hz = (int)lround((double)m->dotClock / ((double)m->hTotal * m->vTotal));
    }
    if (c) XRRFreeCrtcInfo(c);
    if (o) XRRFreeOutputInfo(o);
    if (r) XRRFreeScreenResources(r);
    return hz > 0 ? hz : 60;
}

static int lister(Display *d, tr_display_t *out, int max) {
    int n = 0, garde = 0;
    XRRMonitorInfo *m = XRRGetMonitors(d, DefaultRootWindow(d), True, &n);
    bool principal = false;
    for (int i = 0; m && i < n && garde < max; ++i) {
        if (m[i].width < 2 || m[i].height < 2) continue;
        tr_display_t *e = &out[garde++];
        memset(e, 0, sizeof(*e));
        char *nom = XGetAtomName(d, m[i].name);
        snprintf(e->id, sizeof(e->id), "%s", nom ? nom : "ecran");
        snprintf(e->name, sizeof(e->name), "%s", e->id);
        if (nom) XFree(nom);
        e->x = m[i].x;
        e->y = m[i].y;
        e->width = m[i].width;
        e->height = m[i].height;
        e->scale = 1.0f;
        e->refresh_hz = m[i].noutput > 0 ? cadence_ecran(d, m[i].outputs[0]) : 60;
        e->primary = m[i].primary && !principal;
        principal |= e->primary;
    }
    if (m) XRRFreeMonitors(m);
    if (garde > 0 && !principal) out[0].primary = true;
    return garde;
}

int tsconnect_x11_ecrans(tr_display_t *out, int max) {
    Display *d = out && max > 0 ? ouvrir() : NULL;
    if (!d) return -1;
    int n = lister(d, out, max);
    XCloseDisplay(d);
    return n;
}

/* L'écran demandé, sinon le principal. */
static bool trouver(Display *d, const char *id, tr_display_t *e) {
    tr_display_t l[16];
    int n = lister(d, l, 16), choix = -1;
    for (int i = 0; i < n; ++i) {
        if (id && id[0] && strcmp(l[i].id, id) == 0) { choix = i; break; }
        if (l[i].primary && choix < 0) choix = i;
    }
    if (choix < 0) return false;
    *e = l[choix];
    return true;
}

/* ------------------------------------------------------------------- capture */

struct tsconnect_x11_capture {
    Display *d;
    char ecran[64];
    tr_display_t cible;
    XImage *image;
    XShmSegmentInfo shm;
    int ev_damage, ev_randr;
    bool a_damage;
    Damage damage;
    tr_frame_cb rendre;
    void *contexte;
    pthread_t fil;
    atomic_bool arret, curseur, redemande;
    atomic_int ips;
};

static void liberer_image(tsconnect_x11_capture_t *c) {
    if (!c->image) return;
    XShmDetach(c->d, &c->shm);
    XDestroyImage(c->image);
    XSync(c->d, False);
    shmdt(c->shm.shmaddr);
    c->image = NULL;
}

static bool preparer_image(tsconnect_x11_capture_t *c) {
    liberer_image(c);
    if (!trouver(c->d, c->ecran, &c->cible)) return false;
    int s = DefaultScreen(c->d);
    c->image = XShmCreateImage(c->d, DefaultVisual(c->d, s), (unsigned)DefaultDepth(c->d, s), ZPixmap, NULL, &c->shm,
                               (unsigned)c->cible.width, (unsigned)c->cible.height);
    if (!c->image) return false;
    c->shm.shmid = c->image->bits_per_pixel == 32
        ? shmget(IPC_PRIVATE, (size_t)c->image->bytes_per_line * (size_t)c->image->height, IPC_CREAT | 0600) : -1;
    c->shm.shmaddr = c->shm.shmid >= 0 ? shmat(c->shm.shmid, NULL, 0) : (char *)-1;
    c->shm.readOnly = False;
    bool ok = c->shm.shmaddr != (char *)-1 && XShmAttach(c->d, &c->shm);
    XSync(c->d, False);
    /* Le segment disparaît tout seul une fois détaché des deux côtés, même si le programme est tué. */
    if (c->shm.shmid >= 0) shmctl(c->shm.shmid, IPC_RMID, NULL);
    if (!ok) {
        if (c->shm.shmaddr != (char *)-1) shmdt(c->shm.shmaddr);
        XDestroyImage(c->image);
        c->image = NULL;
        return false;
    }
    c->image->data = c->shm.shmaddr;
    return true;
}

static void dessiner_curseur(tsconnect_x11_capture_t *c) {
    XFixesCursorImage *k = XFixesGetCursorImage(c->d);
    if (!k) return;
    int x0 = k->x - k->xhot - c->cible.x, y0 = k->y - k->yhot - c->cible.y;
    for (int j = 0; j < k->height; ++j) {
        int y = y0 + j;
        if (y < 0 || y >= c->image->height) continue;
        uint32_t *l = (uint32_t *)(void *)(c->image->data + (size_t)y * (size_t)c->image->bytes_per_line);
        for (int i = 0; i < k->width; ++i) {
            int x = x0 + i;
            if (x < 0 || x >= c->image->width) continue;
            uint32_t s = (uint32_t)k->pixels[j * k->width + i], a = s >> 24, f = l[x], r = 0;
            if (a == 0) continue;
            for (int o = 0; o < 24; o += 8) {      /* couleurs déjà multipliées par l'opacité */
                uint32_t v = ((s >> o) & 255) + ((f >> o) & 255) * (255 - a) / 255;
                r |= (v > 255 ? 255 : v) << o;
            }
            l[x] = r;
        }
    }
    XFree(k);
}

static void *fil_capture(void *p) {
    tsconnect_x11_capture_t *c = p;
    Window racine = DefaultRootWindow(c->d);
    bool change = true, a_affiner = false;
    int64_t dernier = 0, veille = 0;
    int px = -1, py = -1;
    while (!atomic_load(&c->arret)) {
        int64_t debut = maintenant_us();
        while (XPending(c->d)) {
            XEvent e;
            XNextEvent(c->d, &e);
            if (c->a_damage && e.type == c->ev_damage + XDamageNotify) {
                XDamageSubtract(c->d, c->damage, None, None);
                change = true;
            } else if (e.type == c->ev_randr + RRScreenChangeNotify) {
                XRRUpdateConfiguration(&e);
                if (!preparer_image(c)) dormir_us(300000);
                change = true;
            }
        }
        if (!c->image && !preparer_image(c)) {
            dormir_us(500000);
            continue;
        }
        if (atomic_load(&c->curseur)) {      /* le curseur bouge sans que l'écran soit redessiné */
            Window f, r;
            int x, y, ax, ay;
            unsigned m;
            if (XQueryPointer(c->d, racine, &r, &f, &x, &y, &ax, &ay, &m) && (x != px || y != py)) {
                px = x;
                py = y;
                change = true;
            }
        }
        if (debut - veille > 30000000) {      /* pas d'écran de veille pendant qu'on est regardé */
            veille = debut;
            XResetScreenSaver(c->d);
        }
        /* Écran immobile : une dernière image, plus nette, puis plus rien. */
        bool affiner = atomic_exchange(&c->redemande, false) || (a_affiner && debut - dernier > 250000);
        if (change || affiner || !c->a_damage) {
            affiner = affiner && !change;
            change = false;
            a_affiner = !affiner;
            if (XShmGetImage(c->d, racine, c->image, c->cible.x, c->cible.y, AllPlanes)) {
                if (atomic_load(&c->curseur)) dessiner_curseur(c);
                dernier = maintenant_us();
                tr_frame_t t = { .width = (uint32_t)c->image->width, .height = (uint32_t)c->image->height,
                                 .stride = (uint32_t)c->image->bytes_per_line, .drm_format = TR_DRM_FORMAT_XRGB8888, .dmabuf_fd = -1,
                                 .shm_data = (const uint8_t *)c->image->data, .pts_us = dernier, .is_settle = affiner,
                                 .shm_size = (size_t)c->image->bytes_per_line * (size_t)c->image->height };
                c->rendre(&t, c->contexte);
            }
        }
        int ips = atomic_load(&c->ips);
        dormir_us(1000000 / (ips > 0 ? ips : 60) - (maintenant_us() - debut));
    }
    return NULL;
}

tsconnect_x11_capture_t *tsconnect_x11_capture_creer(const char *ecran, int ips, bool curseur, tr_frame_cb image, void *contexte) {
    tsconnect_x11_capture_t *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    snprintf(c->ecran, sizeof(c->ecran), "%s", ecran ? ecran : "");
    c->rendre = image;
    c->contexte = contexte;
    atomic_init(&c->arret, false);
    atomic_init(&c->curseur, curseur);
    atomic_init(&c->redemande, false);
    atomic_init(&c->ips, ips);
    c->d = ouvrir();
    int e;
    if (!c->d || !preparer_image(c)) goto rate;
    XRRQueryExtension(c->d, &c->ev_randr, &e);
    XRRSelectInput(c->d, DefaultRootWindow(c->d), RRScreenChangeNotifyMask);
    XFixesQueryExtension(c->d, &e, &e);
    c->a_damage = XDamageQueryExtension(c->d, &c->ev_damage, &e);
    if (c->a_damage) c->damage = XDamageCreate(c->d, DefaultRootWindow(c->d), XDamageReportNonEmpty);
    if (pthread_create(&c->fil, NULL, fil_capture, c) != 0) goto rate;
    return c;
rate:
    liberer_image(c);
    if (c->d) XCloseDisplay(c->d);
    free(c);
    return NULL;
}

void tsconnect_x11_capture_detruire(tsconnect_x11_capture_t *c) {
    if (!c) return;
    atomic_store(&c->arret, true);
    pthread_join(c->fil, NULL);
    liberer_image(c);
    XCloseDisplay(c->d);
    free(c);
}

void tsconnect_x11_capture_cadence(tsconnect_x11_capture_t *c, int ips) { if (c && ips > 0) atomic_store(&c->ips, ips); }
void tsconnect_x11_capture_curseur(tsconnect_x11_capture_t *c, bool v) {
    if (c && atomic_exchange(&c->curseur, v) != v) atomic_store(&c->redemande, true);
}
void tsconnect_x11_capture_redemander(tsconnect_x11_capture_t *c) { if (c) atomic_store(&c->redemande, true); }

/* -------------------------------------------------------------------- saisie */

#define TOUCHES_LIBRES 8
#define DEFIL_PAR_CRAN 40.0      /* pixels demandés par la page pour un cran de molette */

struct tsconnect_x11_saisie {
    Display *d;
    tr_display_t cible;
    double reste_x, reste_y;
    KeyCode libres[TOUCHES_LIBRES];      /* touches sans symbole, prêtées aux caractères absents du clavier */
    KeySym prete[TOUCHES_LIBRES];
    int n_libres, prochaine;
};

static void chercher_libres(tsconnect_x11_saisie_t *s) {
    int min, max, par;
    XDisplayKeycodes(s->d, &min, &max);
    KeySym *t = XGetKeyboardMapping(s->d, (KeyCode)min, max - min + 1, &par);
    for (int k = max; t && k >= min && s->n_libres < TOUCHES_LIBRES; --k) {
        bool vide = true;
        for (int i = 0; i < par; ++i) if (t[(k - min) * par + i] != NoSymbol) vide = false;
        if (vide) s->libres[s->n_libres++] = (KeyCode)k;
    }
    if (t) XFree(t);
}

tsconnect_x11_saisie_t *tsconnect_x11_saisie_creer(const char *ecran) {
    tsconnect_x11_saisie_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->d = ouvrir();
    if (!s->d || !trouver(s->d, ecran, &s->cible)) {
        if (s->d) XCloseDisplay(s->d);
        free(s);
        return NULL;
    }
    XTestGrabControl(s->d, True);
    chercher_libres(s);
    return s;
}

void tsconnect_x11_saisie_viser(tsconnect_x11_saisie_t *s, const char *ecran) { if (s) (void)trouver(s->d, ecran, &s->cible); }

void tsconnect_x11_saisie_detruire(tsconnect_x11_saisie_t *s) {
    if (!s) return;
    KeySym rien = NoSymbol;
    for (int i = 0; i < s->n_libres; ++i) if (s->prete[i]) XChangeKeyboardMapping(s->d, s->libres[i], 1, &rien, 1);
    XCloseDisplay(s->d);
    free(s);
}

static void taille(void *p, uint32_t *w, uint32_t *h) {
    tsconnect_x11_saisie_t *s = p;
    *w = (uint32_t)s->cible.width;
    *h = (uint32_t)s->cible.height;
}

static int bouger(void *p, double x, double y) {
    tsconnect_x11_saisie_t *s = p;
    XTestFakeMotionEvent(s->d, -1, s->cible.x + (int)lround(x), s->cible.y + (int)lround(y), CurrentTime);
    return XFlush(s->d), 0;
}

static int bouton(void *p, int32_t code, uint32_t etat) {
    tsconnect_x11_saisie_t *s = p;
    static const unsigned B[] = { 1, 3, 2, 8, 9 };      /* gauche, droit, milieu, précédent, suivant (0x110…) */
    if (code < 0x110 || code > 0x114) return -1;
    XTestFakeButtonEvent(s->d, B[code - 0x110], etat != 0, CurrentTime);
    return XFlush(s->d), 0;
}

static void crans(tsconnect_x11_saisie_t *s, double *reste, double delta, unsigned moins, unsigned plus) {
    if ((*reste < 0) != (delta < 0)) *reste = 0;      /* changement de sens : pas de retard */
    *reste += delta;
    for (int i = 0; fabs(*reste) >= DEFIL_PAR_CRAN && i < 60; ++i) {
        unsigned b = *reste < 0 ? moins : plus;
        XTestFakeButtonEvent(s->d, b, True, CurrentTime);
        XTestFakeButtonEvent(s->d, b, False, CurrentTime);
        *reste += *reste < 0 ? DEFIL_PAR_CRAN : -DEFIL_PAR_CRAN;
    }
}

static int defiler(void *p, double dx, double dy) {
    tsconnect_x11_saisie_t *s = p;
    if (dy != 0) crans(s, &s->reste_y, dy, 4, 5);
    if (dx != 0) crans(s, &s->reste_x, dx, 6, 7);
    return XFlush(s->d), 0;
}

/* Le clavier X numérote comme le noyau, décalé de 8 : la touche physique, donc la disposition choisie sur ce PC. */
static int touche(void *p, int32_t code, uint32_t etat) {
    tsconnect_x11_saisie_t *s = p;
    if (code <= 0 || code > 247) return -1;
    XTestFakeKeyEvent(s->d, (unsigned)code + 8, etat != 0, CurrentTime);
    return XFlush(s->d), 0;
}

static void frapper(Display *d, KeyCode k) {
    XTestFakeKeyEvent(d, k, True, CurrentTime);
    XTestFakeKeyEvent(d, k, False, CurrentTime);
}

/* La touche et les modificateurs qui donnent ce symbole dans la disposition active. */
static bool dans_la_disposition(Display *d, int groupe, KeySym v, KeyCode *k, int *niveau) {
    int min, max;
    XDisplayKeycodes(d, &min, &max);
    for (int n = 0; n < 4; ++n)
        for (int i = min; i <= max; ++i)
            if (XkbKeycodeToKeysym(d, (KeyCode)i, groupe, n) == v) {
                *k = (KeyCode)i;
                *niveau = n;
                return true;
            }
    return false;
}

static int symbole(void *p, int32_t valeur, uint32_t etat) {
    tsconnect_x11_saisie_t *s = p;
    if (!etat) return 0;      /* appui et relâchement faits ensemble */
    Display *d = s->d;
    XEvent e;
    while (XPending(d)) {      /* disposition changée sur le PC */
        XNextEvent(d, &e);
        if (e.type == MappingNotify) XRefreshKeyboardMapping(&e.xmapping);
    }
    KeySym v = (KeySym)(uint32_t)valeur;
    /* « é » peut s'écrire de deux façons : son nom ancien (0xe9) ou son numéro Unicode. */
    if (v >= 0x01000000 && v <= 0x010000ff) v &= 0xff;
    XkbStateRec st = { 0 };
    XkbGetState(d, XkbUseCoreKbd, &st);
    KeyCode k = 0;
    int niveau = 0;
    bool trouve = dans_la_disposition(d, st.group, v, &k, &niveau);
    if (!trouve && v >= 0x01000000) {      /* « œ », « € »… portent souvent un nom à eux */
        static const struct { uint32_t u; KeySym s; } NOMS[] = { { 0x20ac, XK_EuroSign }, { 0x152, XK_OE }, { 0x153, XK_oe }, { 0x178, XK_Ydiaeresis } };
        for (size_t i = 0; i < sizeof(NOMS) / sizeof(NOMS[0]); ++i)
            if (v == (0x01000000u | NOMS[i].u)) trouve = dans_la_disposition(d, st.group, NOMS[i].s, &k, &niveau);
    }
    if (!trouve) {
        if (s->n_libres == 0) return -1;
        int i = 0;
        while (i < s->n_libres && s->prete[i] != v) ++i;
        if (i == s->n_libres) {
            i = s->prochaine;
            s->prochaine = (i + 1) % s->n_libres;
            if (i == 0) dormir_us(60000);      /* la touche a déjà servi : laisser les applis finir de la lire */
            KeySym deux[2] = { v, v };
            XChangeKeyboardMapping(d, s->libres[i], 2, deux, 1);
            XSync(d, False);
            s->prete[i] = v;
            dormir_us(20000);
        }
        k = s->libres[i];
        niveau = 0;
    }
    unsigned verr = st.locked_mods & LockMask;
    if (verr) XkbLockModifiers(d, XkbUseCoreKbd, LockMask, 0);      /* la casse vient du téléphone */
    KeyCode maj = (niveau & 1) ? XKeysymToKeycode(d, XK_Shift_L) : 0, alt = (niveau & 2) ? XKeysymToKeycode(d, XK_ISO_Level3_Shift) : 0;
    if (alt) XTestFakeKeyEvent(d, alt, True, CurrentTime);
    if (maj) XTestFakeKeyEvent(d, maj, True, CurrentTime);
    frapper(d, k);
    if (maj) XTestFakeKeyEvent(d, maj, False, CurrentTime);
    if (alt) XTestFakeKeyEvent(d, alt, False, CurrentTime);
    if (verr) XkbLockModifiers(d, XkbUseCoreKbd, LockMask, LockMask);
    return XSync(d, False), 0;
}

static void rien(void *p) { (void)p; }

const tr_portal_input_ops_t tsconnect_x11_ops = {
    .ref = rien, .unref = rien, .stream_size = taille, .pointer_motion_abs = bouger, .pointer_button = bouton,
    .pointer_axis = defiler, .keyboard_keycode = touche, .keyboard_keysym = symbole,
};

/* --------------------------------------------------------------- cadre rouge */

void tsconnect_x11_cadre(bool visible) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    static Display *d;
    pthread_mutex_lock(&mu);
    if (!visible) {
        if (d) XCloseDisplay(d);      /* ses fenêtres partent avec elle, même si le programme est tué */
        d = NULL;
    } else if (!d && (d = ouvrir())) {
        tr_display_t e[16];
        int n = lister(d, e, 16);
        const int g = 4;
        XSetWindowAttributes a = { .override_redirect = True, .background_pixel = 0xe5484d };
        for (int i = 0; i < n; ++i) {
            const int r[4][4] = { { e[i].x, e[i].y, e[i].width, g }, { e[i].x, e[i].y + e[i].height - g, e[i].width, g },
                                  { e[i].x, e[i].y, g, e[i].height }, { e[i].x + e[i].width - g, e[i].y, g, e[i].height } };
            for (int j = 0; j < 4; ++j) {
                Window w = XCreateWindow(d, DefaultRootWindow(d), r[j][0], r[j][1], (unsigned)r[j][2], (unsigned)r[j][3], 0,
                                         CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixel, &a);
                XStoreName(d, w, "TailscaleConnect");
                XserverRegion vide = XFixesCreateRegion(d, NULL, 0);
                XFixesSetWindowShapeRegion(d, w, ShapeInput, 0, 0, vide);
                XFixesDestroyRegion(d, vide);
                XMapRaised(d, w);
            }
        }
        XSync(d, False);
    }
    pthread_mutex_unlock(&mu);
}
