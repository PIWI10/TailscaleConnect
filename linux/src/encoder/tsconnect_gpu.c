#include "tsconnect_gpu.h"
#include "tsc_langue.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Juste ce qu'il faut d'EGL, d'OpenGL et de CUDA, chargés à l'exécution comme le fait déjà TailRemote. */
typedef void *EGLDisplay_t, *EGLContext_t, *EGLImage_t, *EGLDevice_t, *EGLSurface_t, *EGLConfig_t;
typedef void *ressource_cuda_t;

#define E_NONE                 0x3038
#define E_HEIGHT               0x3056
#define E_WIDTH                0x3057
#define E_OPENGL_API           0x30A2
#define E_CTX_MAJEUR           0x3098
#define E_CTX_MINEUR           0x30FB
#define E_PLATFORM_DEVICE      0x313F
#define E_CUDA_DEVICE_NV       0x323A
#define E_LINUX_DMA_BUF        0x3270
#define E_DRM_FOURCC           0x3271
#define E_PLAN0_FD             0x3272
#define E_PLAN0_DECALAGE       0x3273
#define E_PLAN0_PAS            0x3274
#define E_PLAN0_MODIF_BAS      0x3443
#define E_PLAN0_MODIF_HAUT     0x3444

#define G_NO_ERROR             0
#define G_TEXTURE_2D           0x0DE1
#define G_UNSIGNED_BYTE        0x1401
#define G_RGBA                 0x1908
#define G_LINEAR               0x2601
#define G_NEAREST              0x2600
#define G_MAG_FILTER           0x2800
#define G_MIN_FILTER           0x2801
#define G_COLOR_BUFFER_BIT     0x4000
#define G_RGBA8                0x8058
#define G_READ_FRAMEBUFFER     0x8CA8
#define G_DRAW_FRAMEBUFFER     0x8CA9
#define G_FRAMEBUFFER_COMPLETE 0x8CD5
#define G_COLOR_ATTACHMENT0    0x8CE0
#define G_TRIANGLES            0x0004
#define G_FRAGMENT_SHADER      0x8B30
#define G_VERTEX_SHADER        0x8B31
#define G_LINK_STATUS          0x8B82
#define G_WRAP_S               0x2802
#define G_WRAP_T               0x2803
#define G_CLAMP_TO_EDGE        0x812F

#define MODIFICATEUR_INCONNU   0x00FFFFFFFFFFFFFFULL
#define NB_IMAGES              6          /* plus que de tampons de capture */

typedef struct {
    uint64_t id;                          /* 0 : libre */
    uint64_t usage;
    EGLImage_t image;
    unsigned tex, fbo;
    uint32_t largeur, hauteur;
} source_t;

struct tsconnect_gpu {
    void *egl_so;
    EGLDisplay_t dpy;
    EGLContext_t ctx;
    uint32_t largeur, hauteur;
    unsigned tex, fbo;
    unsigned programme, vao;              /* réduction ; 0 : recopie simple */
    int u_n, u_pas, u_envers;
    ressource_cuda_t res;
    source_t sources[NB_IMAGES];
    uint64_t horloge;
    bool signale;

    void *(*GetProcAddress)(const char *);
    unsigned (*BindAPI)(unsigned);
    unsigned (*MakeCurrent)(EGLDisplay_t, EGLSurface_t, EGLSurface_t, EGLContext_t);
    unsigned (*DestroyContext)(EGLDisplay_t, EGLContext_t);
    unsigned (*Terminate)(EGLDisplay_t);
    EGLImage_t (*CreateImage)(EGLDisplay_t, EGLContext_t, unsigned, void *, const int *);
    unsigned (*DestroyImage)(EGLDisplay_t, EGLImage_t);

    void (*GenTextures)(int, unsigned *);
    void (*DeleteTextures)(int, const unsigned *);
    void (*BindTexture)(unsigned, unsigned);
    void (*TexParameteri)(unsigned, unsigned, int);
    void (*TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
    unsigned (*GetError)(void);
    void (*Flush)(void);
    void (*GenFramebuffers)(int, unsigned *);
    void (*DeleteFramebuffers)(int, const unsigned *);
    void (*BindFramebuffer)(unsigned, unsigned);
    void (*FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    unsigned (*CheckFramebufferStatus)(unsigned);
    void (*BlitFramebuffer)(int, int, int, int, int, int, int, int, unsigned, unsigned);
    void (*ImageTargetTexture)(unsigned, EGLImage_t);

    unsigned (*CreateShader)(unsigned);
    void (*ShaderSource)(unsigned, int, const char *const *, const int *);
    void (*CompileShader)(unsigned);
    void (*DeleteShader)(unsigned);
    unsigned (*CreateProgram)(void);
    void (*AttachShader)(unsigned, unsigned);
    void (*LinkProgram)(unsigned);
    void (*GetProgramiv)(unsigned, unsigned, int *);
    void (*DeleteProgram)(unsigned);
    void (*UseProgram)(unsigned);
    int (*GetUniformLocation)(unsigned, const char *);
    void (*Uniform2i)(int, int, int);
    void (*Uniform2f)(int, float, float);
    void (*Uniform1f)(int, float);
    void (*GenVertexArrays)(int, unsigned *);
    void (*DeleteVertexArrays)(int, const unsigned *);
    void (*BindVertexArray)(unsigned);
    void (*Viewport)(int, int, int, int);
    void (*DrawArrays)(unsigned, int, int);

    CUresult (*Register)(ressource_cuda_t *, unsigned, unsigned, unsigned);
    CUresult (*Unregister)(ressource_cuda_t);
    CUresult (*Map)(unsigned, ressource_cuda_t *, CUstream);
    CUresult (*Unmap)(unsigned, ressource_cuda_t *, CUstream);
    CUresult (*MappedArray)(void **, ressource_cuda_t, unsigned, unsigned);
    PFN_cuMemcpy2D_v2 Memcpy2D;
};

/* ------------------------------------------------------------ présence */

static bool g_voulu;

static void chercher_bibliotheques(void) {
    const char *choix = getenv("TSCONNECT_ZERO_COPIE");
    if (choix && strcmp(choix, "0") == 0) return;
    choix = getenv("TSCONNECT_ENCODEUR");
    if (choix && strcmp(choix, "vaapi") == 0) return;
    static const char *const noms[] = { "libcuda.so.1", "libnvidia-encode.so.1", "libEGL.so.1" };
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); ++i) {
        void *so = dlopen(noms[i], RTLD_LAZY | RTLD_LOCAL);
        if (!so) return;
        dlclose(so);
    }
    g_voulu = true;
}

bool tsconnect_gpu_voulu(void) {
    static pthread_once_t une_fois = PTHREAD_ONCE_INIT;
    pthread_once(&une_fois, chercher_bibliotheques);
    return g_voulu;
}

/* ------------------------------------------------------------ contexte */

/* L'API choisie est propre à chaque fil : sans BindAPI, rendre le contexte depuis un autre fil que celui qui l'a créé
 * ne rendrait rien, et le fil suivant ne pourrait plus le prendre. */
static bool courant(tsconnect_gpu_t *g, bool oui) {
    return g->MakeCurrent && g->BindAPI && g->BindAPI(E_OPENGL_API) && g->MakeCurrent(g->dpy, NULL, NULL, oui ? g->ctx : NULL) != 0;
}

static bool contexte_egl(tsconnect_gpu_t *g, CUdevice carte) {
    g->egl_so = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!g->egl_so) return false;
    *(void **)&g->GetProcAddress = dlsym(g->egl_so, "eglGetProcAddress");
    if (!g->GetProcAddress) return false;
#define EGL(champ, nom) (*(void **)&(champ) = g->GetProcAddress(nom)) != NULL
    unsigned (*QueryDevices)(int, EGLDevice_t *, int *);
    unsigned (*QueryDeviceAttrib)(EGLDevice_t, int, intptr_t *);
    EGLDisplay_t (*GetPlatformDisplay)(unsigned, void *, const int *);
    unsigned (*Initialize)(EGLDisplay_t, int *, int *);
    EGLContext_t (*CreateContext)(EGLDisplay_t, EGLConfig_t, EGLContext_t, const int *);
    if (!(EGL(QueryDevices, "eglQueryDevicesEXT") && EGL(QueryDeviceAttrib, "eglQueryDeviceAttribEXT") &&
          EGL(GetPlatformDisplay, "eglGetPlatformDisplayEXT") && EGL(Initialize, "eglInitialize") &&
          EGL(g->BindAPI, "eglBindAPI") && EGL(CreateContext, "eglCreateContext") &&
          EGL(g->MakeCurrent, "eglMakeCurrent") && EGL(g->DestroyContext, "eglDestroyContext") &&
          EGL(g->Terminate, "eglTerminate") && EGL(g->CreateImage, "eglCreateImageKHR") &&
          EGL(g->DestroyImage, "eglDestroyImageKHR"))) return false;

    /* La carte qui encode, pas la première venue : sur un portable, l'autre est la puce Intel. */
    EGLDevice_t cartes[16];
    int n = 0;
    if (!QueryDevices(16, cartes, &n)) return false;
    for (int i = 0; i < n && !g->dpy; ++i) {
        intptr_t cuda = -1;
        if (QueryDeviceAttrib(cartes[i], E_CUDA_DEVICE_NV, &cuda) && cuda == carte) {
            g->dpy = GetPlatformDisplay(E_PLATFORM_DEVICE, cartes[i], NULL);
        }
    }
    int maj, min;
    if (!g->dpy || !Initialize(g->dpy, &maj, &min)) {
        g->dpy = NULL;
        return false;
    }
    static const int attributs[] = { E_CTX_MAJEUR, 3, E_CTX_MINEUR, 3, E_NONE };
    if (!g->BindAPI(E_OPENGL_API)) return false;
    g->ctx = CreateContext(g->dpy, NULL, NULL, attributs);
    if (!g->ctx || !courant(g, true)) return false;

    return EGL(g->GenTextures, "glGenTextures") && EGL(g->DeleteTextures, "glDeleteTextures") &&
           EGL(g->BindTexture, "glBindTexture") && EGL(g->TexParameteri, "glTexParameteri") &&
           EGL(g->TexImage2D, "glTexImage2D") && EGL(g->GetError, "glGetError") && EGL(g->Flush, "glFlush") &&
           EGL(g->GenFramebuffers, "glGenFramebuffers") && EGL(g->DeleteFramebuffers, "glDeleteFramebuffers") &&
           EGL(g->BindFramebuffer, "glBindFramebuffer") &&
           EGL(g->FramebufferTexture2D, "glFramebufferTexture2D") &&
           EGL(g->CheckFramebufferStatus, "glCheckFramebufferStatus") &&
           EGL(g->BlitFramebuffer, "glBlitFramebuffer") &&
           EGL(g->ImageTargetTexture, "glEGLImageTargetTexture2DOES");
#undef EGL
}

/* Réduction : moyenne de tous les pixels couverts, au lieu de quatre voisins (texte lisible sur un téléphone).
 * Facultative : si elle manque, la recopie simple fait le travail. */
static void preparer_reduction(tsconnect_gpu_t *g) {
    static const char *const sommets =
        "#version 330 core\nout vec2 uv;\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
        "uv=p;gl_Position=vec4(p*2.0-1.0,0.0,1.0);}";
    static const char *const pixels =
        "#version 330 core\nuniform sampler2D image;uniform ivec2 n;uniform vec2 pas;uniform float envers;"
        "in vec2 uv;out vec4 c;\nvoid main(){vec2 p=vec2(uv.x,mix(uv.y,1.0-uv.y,envers));vec4 t=vec4(0.0);"
        "for(int j=0;j<n.y;++j)for(int i=0;i<n.x;++i)t+=texture(image,p+((vec2(i,j)+0.5)/vec2(n)-0.5)*pas);"
        "c=vec4(t.rgb/float(n.x*n.y),1.0);}";
#define GL(champ, nom) (*(void **)&g->champ = g->GetProcAddress(nom)) != NULL
    if (!(GL(CreateShader, "glCreateShader") && GL(ShaderSource, "glShaderSource") &&
          GL(CompileShader, "glCompileShader") && GL(DeleteShader, "glDeleteShader") &&
          GL(CreateProgram, "glCreateProgram") && GL(AttachShader, "glAttachShader") &&
          GL(LinkProgram, "glLinkProgram") && GL(GetProgramiv, "glGetProgramiv") &&
          GL(DeleteProgram, "glDeleteProgram") && GL(UseProgram, "glUseProgram") &&
          GL(GetUniformLocation, "glGetUniformLocation") && GL(Uniform2i, "glUniform2i") &&
          GL(Uniform2f, "glUniform2f") && GL(Uniform1f, "glUniform1f") &&
          GL(GenVertexArrays, "glGenVertexArrays") && GL(DeleteVertexArrays, "glDeleteVertexArrays") &&
          GL(BindVertexArray, "glBindVertexArray") && GL(Viewport, "glViewport") && GL(DrawArrays, "glDrawArrays"))) return;
#undef GL
    unsigned p = g->CreateProgram();
    for (int i = 0; i < 2; ++i) {
        unsigned s = g->CreateShader(i ? G_FRAGMENT_SHADER : G_VERTEX_SHADER);
        g->ShaderSource(s, 1, i ? &pixels : &sommets, NULL);
        g->CompileShader(s);
        g->AttachShader(p, s);
        g->DeleteShader(s);              /* gardé par le programme jusqu'à sa fin */
    }
    g->LinkProgram(p);
    int lie = 0;
    g->GetProgramiv(p, G_LINK_STATUS, &lie);
    if (!lie) {
        g->DeleteProgram(p);
        return;
    }
    g->u_n = g->GetUniformLocation(p, "n");
    g->u_pas = g->GetUniformLocation(p, "pas");
    g->u_envers = g->GetUniformLocation(p, "envers");
    g->GenVertexArrays(1, &g->vao);
    g->programme = p;
}

static int prelevements(uint32_t source, uint32_t cible) {
    uint32_t n = (source + cible - 1U) / cible;
    return n < 1U ? 1 : (n > 8U ? 8 : (int)n);
}

static void vider_erreurs(tsconnect_gpu_t *g) {
    for (int i = 0; i < 16 && g->GetError() != G_NO_ERROR; ++i) {}
}

static bool texture_de_sortie(tsconnect_gpu_t *g, void *libcuda) {
#define CUDA(champ, nom) (*(void **)&(champ) = dlsym(libcuda, nom)) != NULL
    if (!(CUDA(g->Register, "cuGraphicsGLRegisterImage") && CUDA(g->Unregister, "cuGraphicsUnregisterResource") &&
          CUDA(g->Map, "cuGraphicsMapResources") && CUDA(g->Unmap, "cuGraphicsUnmapResources") &&
          CUDA(g->MappedArray, "cuGraphicsSubResourceGetMappedArray") && CUDA(g->Memcpy2D, "cuMemcpy2D_v2"))) return false;
#undef CUDA
    vider_erreurs(g);
    g->GenTextures(1, &g->tex);
    g->BindTexture(G_TEXTURE_2D, g->tex);
    g->TexParameteri(G_TEXTURE_2D, G_MIN_FILTER, G_NEAREST);
    g->TexParameteri(G_TEXTURE_2D, G_MAG_FILTER, G_NEAREST);
    g->TexImage2D(G_TEXTURE_2D, 0, G_RGBA8, (int)g->largeur, (int)g->hauteur, 0, G_RGBA, G_UNSIGNED_BYTE, NULL);
    g->GenFramebuffers(1, &g->fbo);
    g->BindFramebuffer(G_DRAW_FRAMEBUFFER, g->fbo);
    g->FramebufferTexture2D(G_DRAW_FRAMEBUFFER, G_COLOR_ATTACHMENT0, G_TEXTURE_2D, g->tex, 0);
    if (g->CheckFramebufferStatus(G_DRAW_FRAMEBUFFER) != G_FRAMEBUFFER_COMPLETE || g->GetError() != G_NO_ERROR) return false;
    return g->Register(&g->res, g->tex, G_TEXTURE_2D, 1 /* lecture seule */) == CUDA_SUCCESS;
}

static void oublier(tsconnect_gpu_t *g, source_t *s) {
    if (s->fbo) g->DeleteFramebuffers(1, &s->fbo);
    if (s->tex) g->DeleteTextures(1, &s->tex);
    if (s->image) g->DestroyImage(g->dpy, s->image);
    memset(s, 0, sizeof(*s));
}

tsconnect_gpu_t *tsconnect_gpu_creer(void *libcuda, CUdevice carte, uint32_t largeur, uint32_t hauteur) {
    if (!libcuda || !largeur || !hauteur || !tsconnect_gpu_voulu()) return NULL;
    tsconnect_gpu_t *g = calloc(1, sizeof(*g));
    if (!g) return NULL;
    g->largeur = largeur;
    g->hauteur = hauteur;
    if (!contexte_egl(g, carte) || !texture_de_sortie(g, libcuda)) {
        fprintf(stderr, "%s", tsc_t("[tailscaleconnect] no capture on the NVIDIA card: using shared memory\n",
                                    "[tailscaleconnect] capture sur la carte NVIDIA indisponible : mémoire partagée\n"));
        tsconnect_gpu_detruire(g);
        return NULL;
    }
    preparer_reduction(g);
    courant(g, false);
    return g;
}

void tsconnect_gpu_detruire(tsconnect_gpu_t *g) {
    if (!g) return;
    if (g->ctx && courant(g, true)) {
        if (g->res) g->Unregister(g->res);
        if (g->BlitFramebuffer) {
            for (int i = 0; i < NB_IMAGES; ++i) oublier(g, &g->sources[i]);
            if (g->fbo) g->DeleteFramebuffers(1, &g->fbo);
            if (g->tex) g->DeleteTextures(1, &g->tex);
            if (g->programme) {
                g->DeleteProgram(g->programme);
                g->DeleteVertexArrays(1, &g->vao);
            }
        }
        courant(g, false);
    }
    if (g->ctx) g->DestroyContext(g->dpy, g->ctx);
    /* Pas d'eglTerminate : l'affichage EGL d'une carte est partagé par tout le processus, donc par une autre
     * session qui encode encore. libEGL reste chargée pour la même raison (dlclose ne fait que rendre la main). */
    if (g->egl_so) dlclose(g->egl_so);
    free(g);
}

/* -------------------------------------------------------------- images */

static source_t *ouvrir(tsconnect_gpu_t *g, const tr_frame_t *f) {
    source_t *place = &g->sources[0];
    for (int i = 0; i < NB_IMAGES; ++i) {
        source_t *s = &g->sources[i];
        if (s->id && s->id == f->dmabuf_id) {
            s->usage = ++g->horloge;
            return s;
        }
        if (s->usage < place->usage) place = s;
    }
    oublier(g, place);
    int a[] = {
        E_WIDTH, (int)f->width, E_HEIGHT, (int)f->height, E_DRM_FOURCC, (int)f->drm_format,
        E_PLAN0_FD, f->dmabuf_fd, E_PLAN0_DECALAGE, 0, E_PLAN0_PAS, (int)f->stride,
        E_PLAN0_MODIF_BAS, (int)(uint32_t)f->drm_modifier, E_PLAN0_MODIF_HAUT, (int)(uint32_t)(f->drm_modifier >> 32),
        E_NONE
    };
    if (f->drm_modifier == MODIFICATEUR_INCONNU) a[12] = E_NONE;
    place->image = g->CreateImage(g->dpy, NULL, E_LINUX_DMA_BUF, NULL, a);
    if (!place->image) return NULL;
    vider_erreurs(g);
    g->GenTextures(1, &place->tex);
    g->BindTexture(G_TEXTURE_2D, place->tex);
    g->ImageTargetTexture(G_TEXTURE_2D, place->image);
    g->TexParameteri(G_TEXTURE_2D, G_MIN_FILTER, G_LINEAR);
    g->TexParameteri(G_TEXTURE_2D, G_MAG_FILTER, G_LINEAR);
    g->TexParameteri(G_TEXTURE_2D, G_WRAP_S, G_CLAMP_TO_EDGE);
    g->TexParameteri(G_TEXTURE_2D, G_WRAP_T, G_CLAMP_TO_EDGE);
    g->GenFramebuffers(1, &place->fbo);
    g->BindFramebuffer(G_READ_FRAMEBUFFER, place->fbo);
    g->FramebufferTexture2D(G_READ_FRAMEBUFFER, G_COLOR_ATTACHMENT0, G_TEXTURE_2D, place->tex, 0);
    if (g->CheckFramebufferStatus(G_READ_FRAMEBUFFER) != G_FRAMEBUFFER_COMPLETE || g->GetError() != G_NO_ERROR) {
        oublier(g, place);
        return NULL;
    }
    place->id = f->dmabuf_id;
    place->largeur = f->width;
    place->hauteur = f->height;
    place->usage = ++g->horloge;
    return place;
}

int tsconnect_gpu_copier(tsconnect_gpu_t *g, const tr_frame_t *f, CUdeviceptr dst, size_t pas) {
    if (!g || !f || !f->is_dmabuf || f->dmabuf_fd < 0 || !f->dmabuf_id || !dst) return -1;
    if (!courant(g, true)) return -1;
    int rc = -1;
    source_t *s = ouvrir(g, f);
    if (!s) goto fin;

    int l = (int)s->largeur, h = (int)s->hauteur;
    bool meme_taille = s->largeur == g->largeur && s->hauteur == g->hauteur;
    g->BindFramebuffer(G_READ_FRAMEBUFFER, s->fbo);
    g->BindFramebuffer(G_DRAW_FRAMEBUFFER, g->fbo);
    /* Les lignes gardent l'ordre de la mémoire ; image capturée à l'envers : on lit de bas en haut. */
    if (meme_taille || !g->programme) {
        g->BlitFramebuffer(0, f->y_invert ? h : 0, l, f->y_invert ? 0 : h, 0, 0, (int)g->largeur, (int)g->hauteur,
                           G_COLOR_BUFFER_BIT, meme_taille ? G_NEAREST : G_LINEAR);
    } else {
        g->Viewport(0, 0, (int)g->largeur, (int)g->hauteur);
        g->UseProgram(g->programme);
        g->Uniform2i(g->u_n, prelevements(s->largeur, g->largeur), prelevements(s->hauteur, g->hauteur));
        g->Uniform2f(g->u_pas, 1.0f / (float)g->largeur, 1.0f / (float)g->hauteur);
        g->Uniform1f(g->u_envers, f->y_invert ? 1.0f : 0.0f);
        g->BindVertexArray(g->vao);
        g->BindTexture(G_TEXTURE_2D, s->tex);      /* unité 0, celle du sampler par défaut */
        g->DrawArrays(G_TRIANGLES, 0, 3);
    }
    g->Flush();
    if (g->GetError() != G_NO_ERROR) goto fin;

    if (g->Map(1, &g->res, NULL) != CUDA_SUCCESS) goto fin;   /* attend la fin du dessin */
    void *tableau = NULL;
    if (g->MappedArray(&tableau, g->res, 0, 0) == CUDA_SUCCESS) {
        CUDA_MEMCPY2D c;
        memset(&c, 0, sizeof(c));
        c.srcMemoryType = CU_MEMORYTYPE_ARRAY;
        c.srcArray      = tableau;
        c.dstMemoryType = CU_MEMORYTYPE_DEVICE;
        c.dstDevice     = dst;
        c.dstPitch      = pas;
        c.WidthInBytes  = (size_t)g->largeur * 4U;
        c.Height        = g->hauteur;
        if (g->Memcpy2D(&c) == CUDA_SUCCESS) rc = 0;
    }
    g->Unmap(1, &g->res, NULL);
fin:
    if (rc != 0 && !g->signale) {
        g->signale = true;
        fprintf(stderr, tsc_t("[tailscaleconnect] picture from the NVIDIA card refused (%ux%u, modifier 0x%llx): using shared memory\n", "[tailscaleconnect] image de la carte NVIDIA refusée (%ux%u, modificateur 0x%llx) : mémoire partagée\n"),
                f->width, f->height, (unsigned long long)f->drm_modifier);
    }
    courant(g, false);
    return rc;
}
