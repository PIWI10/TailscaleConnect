/* TailscaleConnect : image de l'écran donnée à NVENC sans repasser par la mémoire du processeur.
 *
 * Le compositeur dessine dans un tampon partagé (dmabuf) de la carte NVIDIA ; on l'ouvre comme texture OpenGL
 * (EGL, sans fenêtre), la carte le recopie à la taille du flux (réduction comprise) dans une texture que CUDA
 * lit, puis dans le tampon d'entrée de NVENC. Au moindre refus l'appelant revient à la mémoire partagée. */
#pragma once

#include "tr_capture.h"
#include "tr_nvenc_abi.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct tsconnect_gpu tsconnect_gpu_t;

/* À demander avant d'allouer les tampons de capture sur la carte NVIDIA. Faux si TSCONNECT_ZERO_COPIE=0, si
 * TSCONNECT_ENCODEUR=vaapi, ou s'il manque libcuda, libnvidia-encode ou libEGL. */
bool tsconnect_gpu_voulu(void);

/* Le contexte CUDA doit être courant sur le fil appelant, ici comme dans les deux fonctions suivantes. */
tsconnect_gpu_t *tsconnect_gpu_creer(void *libcuda, CUdevice carte, uint32_t largeur, uint32_t hauteur);

/* Recopie l'image dans dst (octets R, G, B, A : NV_ENC_BUFFER_FORMAT_ABGR). 0 si tout est fait. */
int tsconnect_gpu_copier(tsconnect_gpu_t *g, const tr_frame_t *image, CUdeviceptr dst, size_t pas);

void tsconnect_gpu_detruire(tsconnect_gpu_t *g);
