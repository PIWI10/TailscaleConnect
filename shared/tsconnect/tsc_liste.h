/* TailscaleConnect : la liste des appareils autorisés et l'historique, communs à Linux, Windows et macOS.
 *
 * Comme la garde, ce code ne lit ni n'écrit aucun fichier et ne lance rien : l'hôte lui donne le texte de garde.json, les
 * empreintes et les appareils du tailnet, et enregistre lui-même le nouveau texte. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Un appareil du tailnet, tel que Tailscale le décrit à l'hôte. nom : première étiquette du nom MagicDNS, celle que compare la garde. */
typedef struct {
    char nom[64];
    char id[64];
    char os[32];
    char ip[64];
    bool en_ligne;
} tsc_pair_t;

/* Remplit nom à partir du nom MagicDNS ; vide s'il ne tient pas. Les autres textes trop longs : vides aussi, jamais raccourcis. */
void tsc_pair_remplir(tsc_pair_t *p, const char *dns, const char *id, const char *os, const char *ip, bool en_ligne);

/* ---- changer la liste ---- */

typedef enum {
    TSC_CHG_FAIT = 0,
    TSC_CHG_NOM,               /* nom ou action refusés */
    TSC_CHG_ILLISIBLE,         /* garde.json abîmé : rien n'est changé */
    TSC_CHG_PLEINE,
    TSC_CHG_PAS_SUR_LA_LISTE,
    TSC_CHG_PAS_SUR_LE_TAILNET,
    TSC_CHG_SANS_TAILSCALE,    /* Tailscale ne répond pas : impossible de vérifier */
    TSC_CHG_RESEAU_LOCAL,      /* « toujours » n'existe pas pour lui */
    TSC_CHG_SANS_ID,
} tsc_changement_t;

/* action : « autoriser », « regarder » (autoriser sans rien toucher), « retirer », « toujours » (ne plus demander), « demander ».
 * L'identifiant vient des empreintes ou du tailnet, jamais de l'appelant. json NULL : pas encore de fichier. empreintes NULL : pas de
 * fichier ; présent mais illisible, passer "". pairs NULL : Tailscale ne répond pas. Rend le nouveau garde.json (à libérer par
 * tsc_liste_liberer), ou NULL si rien n'est à écrire. */
char *tsc_liste_changer(const char *json, const char *empreintes, const tsc_pair_t *pairs, size_t nb_pairs, const char *nom, const char *action,
                        tsc_changement_t *resultat);
/* La phrase à montrer, réussite ou refus. */
void tsc_changement_message(tsc_changement_t resultat, const char *nom, const char *action, char *out, size_t cap);
/* L'événement à écrire au journal après une réussite ; *detail peut être NULL. */
const char *tsc_changement_evenement(const char *action, const char **detail);

/* ---- lire ---- */

/* {"appareils":[{nom, os, ip, en_ligne, connu, autorise, controle, sans_demander}]} ; autorisés d'abord. sans_demander : ce PC ne
 * demandera rien, par ce choix ou parce qu'il ne demande à personne. pairs peut être NULL. */
char *tsc_liste_json(const char *reglages, const tsc_pair_t *pairs, size_t nb_pairs);
/* {"evenements":[{quand, genre, appareil, texte, en_cours, duree_s, fois}]}, du plus récent au plus ancien. */
char *tsc_historique_json(const char *journal, size_t max);
void tsc_liste_liberer(char *texte);

/* ---- les morceaux, pour les tests ---- */

typedef enum { TSC_LISTE_FAITE = 0, TSC_LISTE_INCHANGEE, TSC_LISTE_ILLISIBLE, TSC_LISTE_PLEINE } tsc_liste_t;
/* Nouveau texte de garde.json, tout le reste gardé (certificat, clés inconnues, ordre). id : identifiant Tailscale à épingler, NULL
 * ou vide pour ne pas y toucher. */
char *tsc_liste_autoriser(const char *json, const char *nom, const char *id, bool controle, tsc_liste_t *resultat);
/* « Toujours accepter » (sans_demander) ou non ; droits et reste inchangés. La garde exige un identifiant : id est écrit s'il manque. */
char *tsc_liste_confiance(const char *json, const char *nom, const char *id, bool sans_demander, tsc_liste_t *resultat);
/* Change « accord_sur_le_pc », et lui seul. NULL si le texte est illisible. */
char *tsc_liste_accord(const char *json, bool demander);
char *tsc_liste_retirer(const char *json, const char *nom, tsc_liste_t *resultat);

#ifdef __cplusplus
}
#endif
