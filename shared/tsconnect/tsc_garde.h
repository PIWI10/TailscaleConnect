/* TailscaleConnect : les décisions de la garde, communes à Linux, Windows et macOS.
 *
 * Qui entre, à quelles conditions, pour quoi faire : tout se décide ici, et seulement ici. Ce code n'attend jamais,
 * ne lit ni n'écrit aucun fichier, ne lance rien, ne connaît pas l'heure : l'hôte lui donne l'identité Tailscale de
 * l'appelant, la requête et l'instant ; il attend, affiche et enregistre lui-même. Une instance n'est pas protégée
 * contre les accès simultanés : l'hôte tient son verrou autour de chaque appel.
 *
 * Dans le doute, on refuse : identité inconnue ou incomplète, réglages illisibles, route qu'on ne connaît pas. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TSC_ATTENTE_ACCORD_MS 55000    /* une demande sans réponse se ferme après ce délai */
#define TSC_DUREE_REFUS_MS    120000   /* après un refus ou une coupure, pas de nouvelle demande avant */

typedef struct tsc_garde tsc_garde_t;

tsc_garde_t *tsc_garde_creer(void);
void tsc_garde_detruire(tsc_garde_t *g);

/* Événements du journal, en français comme sous Linux. appareil n'est jamais vide ; ip et detail peuvent être NULL.
 * Appelé pendant les autres fonctions, donc sous le verrou de l'hôte : enregistrer, ne pas rappeler la garde. */
typedef void (*tsc_journal_fn)(void *donnees, const char *evenement, const char *appareil, const char *ip, const char *detail);
void tsc_garde_journal(tsc_garde_t *g, tsc_journal_fn fn, void *donnees);

/* Ligne JSON (sans retour à la ligne) d'un événement, la même sur les trois systèmes. À libérer par tsc_liberer. */
char *tsc_ligne_journal(const char *quand, const char *evenement, const char *appareil, const char *ip, const char *detail);
void tsc_liberer(char *texte);

/* ---- réglages (garde.json) ---- */

/* Contenu à écrire quand le fichier n'existe pas : aucun appareil autorisé. */
const char *tsc_reglages_defaut(void);

/* Faux si le texte est illisible : les réglages précédents restent, ou, s'il n'y en a jamais eu, aucun appareil. */
bool tsc_garde_regler(tsc_garde_t *g, const char *json, size_t longueur);

bool tsc_garde_reseau_local(const tsc_garde_t *g);
bool tsc_garde_verifier_maj(const tsc_garde_t *g);
int tsc_garde_nb_appareils(const tsc_garde_t *g);

/* ---- identifiants épinglés (empreintes.json) ---- */

/* json NULL : pas encore de fichier. Fichier présent mais illisible : passer "" ; seuls les appareils dont l'identifiant est écrit
 * dans garde.json sont alors admis, et le fichier n'est pas remplacé. */
void tsc_garde_lire_empreintes(tsc_garde_t *g, const char *json, size_t longueur);
/* Texte à enregistrer si un appareil vient d'être épinglé, NULL sinon. À libérer par tsc_liberer. */
char *tsc_garde_empreintes_a_ecrire(tsc_garde_t *g);

/* ---- requêtes ---- */

typedef struct {
    const char *ip;        /* adresse de l'appelant, donnée par tailscaled et non par un en-tête quelconque */
    const char *nom;       /* nom MagicDNS complet ou court ; vide si inconnu */
    const char *id;        /* StableID Tailscale ; vide si inconnu */
    bool reseau_local;     /* arrivé par le mode réseau local (jeton), sans identité Tailscale */
} tsc_appelant_t;

typedef enum {
    TSC_LAISSER = 0,       /* la requête continue vers l'hôte */
    TSC_REFUSER,           /* répondre statut + message, rien d'autre */
    TSC_ATTENDRE,          /* demander l'accord si `demander`, puis attendre tsc_garde_etat */
} tsc_verdict_t;

typedef struct {
    tsc_verdict_t verdict;
    int statut;            /* 403 ou 503, si refus */
    const char *message;   /* phrase pour l'appelant, si refus, dans la langue choisie (tsc_langue.h) */
    bool demander;         /* première requête de cet appareil : afficher la demande */
    bool controle;         /* l'appareil aura le contrôle (sinon : regarder seulement) */
    char nom[64];          /* nom court, à afficher */
    uint32_t demande;      /* numéro de la demande en attente : une vieille fenêtre ne répond pas à la suivante */
} tsc_decision_t;

tsc_decision_t tsc_garde_examiner(tsc_garde_t *g, uint64_t maintenant_ms, const tsc_appelant_t *qui,
                                  const char *methode, const char *chemin);

typedef enum { TSC_AUCUN = 0, TSC_EN_ATTENTE, TSC_ACCORDE, TSC_REFUSE } tsc_etat_t;

/* Où en est cet appareil. L'hôte l'interroge pendant l'attente : TSC_ACCORDE, continuer ; TSC_EN_ATTENTE, patienter ;
 * le reste, refuser. Une demande dépassée devient TSC_AUCUN d'elle-même. */
tsc_etat_t tsc_garde_etat(tsc_garde_t *g, uint64_t maintenant_ms, const char *ip);

/* Réponse à la fenêtre affichée pour cette adresse (source : « notification », « fenêtre »…). Sans effet si la demande
 * n'est plus en attente. */
bool tsc_garde_repondre(tsc_garde_t *g, uint64_t maintenant_ms, const char *ip, bool accepter, const char *source);
/* Les conditions choisies en acceptant. Elles ne peuvent que restreindre : un appareil qui regarde seulement ne gagne rien. */
typedef struct {
    int duree_min;         /* 0 : durée des réglages, pour se connecter ; sinon l'accès s'arrête au bout de ces minutes */
    bool regarder;         /* regarder seulement, pour cet accord */
} tsc_accord_t;
bool tsc_garde_accorder(tsc_garde_t *g, uint64_t maintenant_ms, const char *ip, const tsc_accord_t *accord, const char *source);
int tsc_garde_accorder_nom(tsc_garde_t *g, uint64_t maintenant_ms, const char *nom, const tsc_accord_t *accord, const char *source);
/* La demande portant ce numéro attend-elle encore ? */
bool tsc_garde_demande_en_cours(tsc_garde_t *g, uint64_t maintenant_ms, const char *ip, uint32_t demande);
/* La fenêtre s'est fermée sans choix. */
void tsc_garde_sans_reponse(tsc_garde_t *g, uint64_t maintenant_ms, const char *ip);
/* Réponse par le nom (commande, widget). On n'accorde qu'une demande en cours ; renvoie le nombre d'appareils changés. */
int tsc_garde_repondre_nom(tsc_garde_t *g, uint64_t maintenant_ms, const char *nom, bool accepter, const char *source);

/* Clavier, souris, presse-papiers et fichiers interdits à cette adresse ? Vrai pour toute adresse inconnue, et pour un appareil
 * refusé, coupé ou dont le temps est écoulé. À reposer au moment d'agir, pas seulement à l'arrivée de la requête. */
bool tsc_garde_regarder_seulement(const tsc_garde_t *g, const char *ip);

/* ---- sessions ---- */

/* À appeler environ une fois par seconde avec les adresses des sessions ouvertes : expirations, ouvertures, fermetures. */
void tsc_garde_tour(tsc_garde_t *g, uint64_t maintenant_ms, const char *const *ips, int n);
int tsc_garde_nb_sessions(const tsc_garde_t *g);

/* Faux si la session ouverte depuis cette adresse doit être fermée : appareil retiré de la liste ou refusé, accès limité arrivé
 * à son terme, réseau local refermé. L'hôte pose la question à chaque tour, et ferme. */
bool tsc_garde_session_permise(const tsc_garde_t *g, const char *ip);
/* L'hôte vient de la fermer : le journal dit pourquoi. */
void tsc_garde_noter_arret(tsc_garde_t *g, const char *ip);

/* « Tout couper » : retire tous les accords. L'hôte ferme lui-même ses sessions et en donne le nombre. */
void tsc_garde_couper(tsc_garde_t *g, uint64_t maintenant_ms, int sessions_fermees);

/* État complet pour la commande, le widget et la fenêtre. À libérer par tsc_liberer. */
char *tsc_garde_etat_json(tsc_garde_t *g, uint64_t maintenant_ms);

#ifdef __cplusplus
}
#endif
