#include "tsconnect_reglages.h"

#include "tr_json.h"
#include "tr_tailscale.h"
#include "tsc_garde.h"
#include "tsc_langue.h"
#include "tsconnect_fichiers.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void noter(const char *evenement, const char *nom, const char *detail) {
    char chemin[PATH_MAX], quand[40];
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", chemin, sizeof(chemin));
    tsconnect_creer_parents(chemin);
    tsconnect_maintenant_iso(quand, sizeof(quand));
    char *ligne = tsc_ligne_journal(quand, evenement, nom, NULL, detail);
    FILE *f = ligne ? fopen(chemin, "a") : NULL;
    if (f) {
        fprintf(f, "%s\n", ligne);
        fclose(f);
    }
    tsc_liberer(ligne);
}

/* Les appareils du tailnet, ou NULL si Tailscale ne répond pas. */
static const tsc_pair_t *tailnet(size_t *n) {
    static tr_ts_status_t st;      /* gros : hors de la pile */
    static tsc_pair_t pairs[TR_TS_MAX_PEERS];
    *n = 0;
    if (tr_tailscale_query(&st, TR_TS_DEFAULT_HTTPS_PORT) != 0 || !st.running) return NULL;
    for (size_t i = 0; i < st.peer_count && i < TR_TS_MAX_PEERS; ++i) {
        const tr_ts_peer_t *p = &st.peers[i];
        tsc_pair_remplir(&pairs[(*n)++], p->dns, p->id, p->os, p->ipv4, p->online);
    }
    return pairs;
}

int tsconnect_changer_liste(const char *prog, const char *nom, const char *action) {
    if (!nom) {
        fprintf(stderr, tsc_t("Usage: %s %s <device-name>%s\n", "Usage : %s %s <nom de l'appareil>%s\n"), prog,
                tsc_commande_montree(strcmp(action, "regarder") == 0 ? "autoriser" : action),
                strcmp(action, "autoriser") == 0 ? tsc_t(" [--watch]", " [--regarder]") : "");
        return 2;
    }
    char chemin[PATH_MAX], empreintes[PATH_MAX], message[256];
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", chemin, sizeof(chemin));
    tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/empreintes.json", empreintes, sizeof(empreintes));
    size_t n = 0;
    const tsc_pair_t *pairs = strcmp(action, "retirer") == 0 ? NULL : tailnet(&n);
    char *avant = tsconnect_lire(chemin, 65536, false, NULL), *connues = tsconnect_lire(empreintes, 65536, false, NULL);
    tsc_changement_t res;
    char *apres = tsc_liste_changer(avant, connues, pairs, n, nom, action, &res);
    free(avant);
    free(connues);
    tsc_changement_message(res, nom, action, message, sizeof(message));
    if (!apres) {
        fprintf(stderr, "%s\n", message);
        return res == TSC_CHG_NOM ? 2 : 1;
    }
    tsconnect_creer_parents(chemin);
    bool ecrit = tsconnect_remplacer(chemin, apres);
    tsc_liste_liberer(apres);
    if (!ecrit) {
        fprintf(stderr, tsc_t("Cannot write %s.\n", "Impossible d'écrire %s.\n"), chemin);
        return 1;
    }
    const char *detail, *evenement = tsc_changement_evenement(action, &detail);
    noter(evenement, nom, detail);
    puts(message);
    return 0;
}

static void ecrire_duree(long long s) {
    if (s >= 3600) printf(tsc_t(" for %lld h %02lld", " pendant %lld h %02lld"), s / 3600, s / 60 % 60);
    else if (s >= 60) printf(tsc_t(" for %lld min", " pendant %lld min"), s / 60);
    else printf(tsc_t(" for %lld s", " pendant %lld s"), s);
}

int tsconnect_reglages_cli(int argc, char **argv) {
    if (argc < 2) return -1;
    const char *cmd = argv[1], *mot = NULL;
    bool retirer = strcmp(cmd, "retirer") == 0, autoriser = strcmp(cmd, "autoriser") == 0;
    bool liste = strcmp(cmd, "liste") == 0, historique = strcmp(cmd, "historique") == 0;
    bool toujours = strcmp(cmd, "toujours") == 0, demander = strcmp(cmd, "demander") == 0;
    if (!retirer && !autoriser && !liste && !historique && !toujours && !demander) return -1;
    bool json = false, regarder = false;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0 && (liste || historique)) json = true;
        else if (strcmp(argv[i], "--regarder") == 0 && autoriser) regarder = true;
        else if (argv[i][0] != '-' && !mot && !liste) mot = argv[i];
        else {
            fprintf(stderr, tsc_t("Unknown option: %s\n", "Option inconnue : %s\n"), argv[i]);
            return 2;
        }
    }
    if (retirer || autoriser || toujours || demander) return tsconnect_changer_liste(argv[0], mot, regarder ? "regarder" : cmd);
    char chemin[PATH_MAX];
    if (historique) {
        tsconnect_dossier_xdg("XDG_STATE_HOME", ".local/state", "tailscaleconnect/journal.jsonl", chemin, sizeof(chemin));
        char *journal = tsconnect_lire(chemin, 512 * 1024, true, NULL);
        long n = mot ? strtol(mot, NULL, 10) : 20;
        char *out = tsc_historique_json(journal, n > 0 ? (size_t)n : 20);
        free(journal);
        if (json) puts(out ? out : "{\"evenements\":[]}");
        else {
            tr_jv_t *r = out ? tr_json_parse(out, strlen(out)) : NULL;
            const tr_jv_t *l = tr_jv_get(r, "evenements");
            if (tr_jv_len(l) == 0) puts(tsc_t("Nothing yet.", "Rien pour l'instant."));
            for (size_t i = 0; i < tr_jv_len(l); ++i) {
                const tr_jv_t *e = tr_jv_at(l, i);
                printf("  %.10s %.5s  %-20s %s", tr_jv_str(tr_jv_get(e, "quand"), ""), tr_jv_str(tr_jv_get(e, "quand"), "           ") + 11,
                       tr_jv_str(tr_jv_get(e, "appareil"), ""), tr_jv_str(tr_jv_get(e, "texte"), ""));
                if (tr_jv_bool(tr_jv_get(e, "en_cours"), false)) printf("%s", tsc_t(", right now", ", en ce moment"));
                else if (tr_jv_get(e, "duree_s")) ecrire_duree(tr_jv_i64(tr_jv_get(e, "duree_s"), 0));
                if (tr_jv_get(e, "fois")) printf(tsc_t(", %d times", ", %d fois"), (int)tr_jv_i64(tr_jv_get(e, "fois"), 1));
                putchar('\n');
            }
            tr_json_free(r);
        }
        free(out);
        return 0;
    }
    tsconnect_dossier_xdg("XDG_CONFIG_HOME", ".config", "tailscaleconnect/garde.json", chemin, sizeof(chemin));
    char *reglages = tsconnect_lire(chemin, 65536, false, NULL);
    size_t nb = 0;
    const tsc_pair_t *pairs = tailnet(&nb);
    char *out = tsc_liste_json(reglages, pairs, nb);
    free(reglages);
    if (json) puts(out ? out : "{\"appareils\":[]}");
    else {
        tr_jv_t *r = out ? tr_json_parse(out, strlen(out)) : NULL;
        const tr_jv_t *l = tr_jv_get(r, "appareils");
        for (size_t i = 0; i < tr_jv_len(l); ++i) {
            const tr_jv_t *a = tr_jv_at(l, i);
            bool ok = tr_jv_bool(tr_jv_get(a, "autorise"), false);
            printf("  %-26s %-9s %-10s %s%s\n", tr_jv_str(tr_jv_get(a, "nom"), ""), tr_jv_str(tr_jv_get(a, "os"), ""),
                   tr_jv_bool(tr_jv_get(a, "en_ligne"), false) ? tsc_t("online", "en ligne") : tsc_t("offline", "hors ligne"),
                   !ok ? "—" : tr_jv_bool(tr_jv_get(a, "controle"), false) ? tsc_t("allowed", "autorisé") : tsc_t("watch only", "regarder seulement"),
                   ok && tr_jv_bool(tr_jv_get(a, "sans_demander"), false) ? tsc_t(", without asking", ", sans demander") : "");
        }
        tr_json_free(r);
    }
    free(out);
    return 0;
}
