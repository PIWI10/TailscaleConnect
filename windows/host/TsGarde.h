#pragma once
// TailscaleConnect : la garde sous Windows. Les décisions sont dans shared/tsconnect/tsc_garde.c, les mêmes que sous
// Linux et macOS. Ici : fichiers, attente de l'accord, fenêtres.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "tsc_liste.h"

namespace tv {

struct GardeRefus {
    int statut = 403;
    std::string message;
};

class Garde {
public:
    struct Appelant {
        std::string ip;
        std::string nom;          // nom MagicDNS, vide si inconnu
        std::string id;           // StableID Tailscale, vide si inconnu
        bool reseauLocal = false;
    };
    // Réponse de l'utilisateur : vrai, faux, ou rien (fenêtre fermée ou jamais vue).
    using Repondre = std::function<void(std::optional<bool>)>;
    // Affiche la demande et rappelle Repondre quand il y a une réponse ; ne doit pas bloquer. `attendue` devient faux quand
    // elle n'a plus d'objet (réponse par la commande, délai, arrêt) : la fenêtre doit alors se fermer.
    using Demander = std::function<void(const std::string& nom, const std::string& ip, bool controle, Repondre,
                                        std::function<bool()> attendue)>;
    // Appareils en session (vide : plus personne). Appelé à chaque changement.
    using Montrer = std::function<void(const std::vector<std::string>& noms)>;

    Garde();
    ~Garde();
    Garde(const Garde&) = delete;
    Garde& operator=(const Garde&) = delete;

    // dossier : garde.json, empreintes.json et journal.jsonl. Avant cet appel, la garde refuse tout le monde.
    void demarrer(const std::wstring& dossier, Demander demander, Montrer montrer);
    // Rend la main à toutes les requêtes en attente (refusées) et ferme les fenêtres.
    void arreter();

    // Rien : laisser passer. Sinon répondre ce refus. Peut attendre l'accord près d'une minute : ne tenir aucun verrou.
    std::optional<GardeRefus> filtrer(const Appelant& qui, const std::string& methode, const std::string& chemin);

    bool reseauLocal();
    bool regarderSeulement(const std::string& ip);

    std::string etat();
    // minutes : 0, durée des réglages ; sinon la session s'arrête au bout de ce temps. regarder : sans rien toucher, pour cette fois.
    int decider(const std::string& nom, bool accepter, int minutes = 0, bool regarder = false);
    void couper(int sessionsFermees);

    // La liste des appareils, pour la commande et le menu de l'icône. pairs vide de valeur : Tailscale ne répond pas.
    struct Changement { bool fait = false; std::string message; };
    Changement changer(const std::string& nom, const std::string& action, const std::optional<std::vector<tsc_pair_t>>& pairs);
    std::string liste(const std::optional<std::vector<tsc_pair_t>>& pairs);
    std::string historique(size_t max);
    void tour(const std::vector<std::string>& ips);
    // Sessions à fermer parmi ces adresses : appareil retiré de la liste ou refusé, réseau local refermé. Déjà notées au journal.
    std::vector<std::string> aFermer(const std::vector<std::string>& ips);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

// Fenêtres réelles (TsGardeFenetres.cpp). `couper` est appelé quand on clique sur le bandeau rouge.
Garde::Demander fenetreDemande();
Garde::Montrer bandeauSession(std::function<void()> couper);
void fermerBandeauSession();

} // namespace tv
