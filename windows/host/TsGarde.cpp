#include "TsGarde.h"
#include "ProtectedFs.h"
#include "SettingsStore.h"
#include "Tailnet.h"
#include "TsLangue.h"
#include "WinFs.h"
#include "tsc_garde.h"
#include <algorithm>
#include <windows.h>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <map>
#include <mutex>

namespace tv {
namespace {
constexpr size_t kMaxReglages = 64 * 1024;
constexpr size_t kMaxJournal = 512 * 1024;

// finSeulement : un fichier plus gros que max est lu par la fin (journal) ; sinon il est ignoré.
std::string lire(const std::wstring& chemin, size_t max = kMaxReglages, bool finSeulement = false) {
    HANDLE f = CreateFileW(chemin.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::string out;
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER taille{};
    if (settings::proprietaireDeConfiance(f) && GetFileInformationByHandle(f, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        GetFileSizeEx(f, &taille) && taille.QuadPart > 0 && (finSeulement || taille.QuadPart <= static_cast<LONGLONG>(max))) {
        LARGE_INTEGER debut{};
        debut.QuadPart = std::max<LONGLONG>(0, taille.QuadPart - static_cast<LONGLONG>(max));
        if (debut.QuadPart > 0) SetFilePointerEx(f, debut, nullptr, FILE_BEGIN);
        out.resize(static_cast<size_t>(taille.QuadPart - debut.QuadPart));
        DWORD lu = 0;
        if (!ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &lu, nullptr)) lu = 0;
        out.resize(lu);
    }
    CloseHandle(f);
    // Le Bloc-notes ajoute parfois une marque UTF-8 en tête.
    if (out.size() >= 3 && out.compare(0, 3, "\xEF\xBB\xBF") == 0) out.erase(0, 3);
    return out;
}

std::string maintenantIso() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    if (localtime_s(&local, &t) != 0) return {};
    char buf[40]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S%z", &local);
    return buf;
}
} // namespace

void choisirLangue() {
    wchar_t force[16]{};
    const DWORD n = GetEnvironmentVariableW(L"TSCONNECT_LANGUE", force, 16);
    tsc_langue_choisir((n > 0 && n < 16 ? i18n::toUtf8(force) : resolvedLanguage()).c_str());
}

struct Garde::Impl {
    std::mutex mutex;
    std::condition_variable cv;
    tsc_garde_t* g = tsc_garde_creer();
    std::map<std::string, int> attentes;      // requêtes qui attendent un accord, par adresse
    std::wstring dossier;
    ULONGLONG dateReglages = 0;
    bool demarree = false;
    bool arret = false;
    Demander demander;
    Montrer montrer;
    std::vector<std::string> enSession;      // noms affichés
    bool sessionsChangees = false;

    ~Impl() { tsc_garde_detruire(g); }

    static uint64_t maintenant() { return GetTickCount64(); }
    std::wstring fichier(const wchar_t* nom) const { return fs::join(dossier, nom); }

    // Verrou tenu.
    void noter(const char* evenement, const char* appareil, const char* ip, const char* detail) {
        if (std::string_view(evenement) == "session_ouverte") {
            enSession.emplace_back(appareil);
            sessionsChangees = true;
        } else if (std::string_view(evenement) == "session_fermee") {
            for (auto it = enSession.begin(); it != enSession.end(); ++it) {
                if (*it == appareil) { enSession.erase(it); break; }
            }
            sessionsChangees = true;
        }
        char* ligne = tsc_ligne_journal(maintenantIso().c_str(), evenement, appareil, ip, detail);
        if (!ligne) return;
        std::string texte = std::string(ligne) + "\n";
        tsc_liberer(ligne);
        HANDLE f = CreateFileW(fichier(L"journal.jsonl").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;
        DWORD ecrit = 0;
        WriteFile(f, texte.data(), static_cast<DWORD>(texte.size()), &ecrit, nullptr);
        CloseHandle(f);
    }

    // Verrou tenu. Relit garde.json s'il a changé ; illisible, les réglages d'avant restent (ou personne n'entre).
    void recharger() {
        if (!demarree) return;
        const std::wstring chemin = fichier(L"garde.json");
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (!GetFileAttributesExW(chemin.c_str(), GetFileExInfoStandard, &info)) {
            const std::string defaut = tsc_reglages_defaut();
            fs::writeFileAtomicExclusive(chemin, L"garde", defaut.data(), defaut.size());
            if (!GetFileAttributesExW(chemin.c_str(), GetFileExInfoStandard, &info)) return;
        }
        const ULONGLONG date = (static_cast<ULONGLONG>(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
        if (date == dateReglages) return;
        const std::string texte = lire(chemin);
        if (texte.empty()) return;            // en cours d'écriture : au prochain tour
        dateReglages = date;
        tsc_garde_regler(g, texte.data(), texte.size());
    }

    // Verrou tenu.
    void sauverEmpreintes() {
        char* json = tsc_garde_empreintes_a_ecrire(g);
        if (!json) return;
        const std::string texte = std::string(json) + "\n";
        tsc_liberer(json);
        fs::writeFileAtomicExclusive(fichier(L"empreintes.json"), L"empreintes", texte.data(), texte.size());
    }
};

Garde::Garde() : impl_(std::make_shared<Impl>()) {
    if (!impl_->g) __fastfail(FAST_FAIL_FATAL_APP_EXIT);      // jamais d'hôte sans garde
}
Garde::~Garde() { arreter(); }

void Garde::demarrer(const std::wstring& dossier, Demander demander, Montrer montrer) {
    std::lock_guard lock(impl_->mutex);
    impl_->dossier = dossier;
    impl_->demander = std::move(demander);
    impl_->montrer = std::move(montrer);
    impl_->demarree = !dossier.empty();
    impl_->arret = false;
    tsc_garde_journal(impl_->g, [](void* d, const char* e, const char* a, const char* ip, const char* detail) {
        static_cast<Impl*>(d)->noter(e, a, ip, detail);
    }, impl_.get());
    impl_->recharger();
    if (impl_->demarree) {
        const std::string empreintes = lire(impl_->fichier(L"empreintes.json"));
        // Là, mais illisible (abîmé, ou pas au bon propriétaire) : personne n'est épinglé à neuf, et il n'est pas remplacé.
        const std::wstring chemin = impl_->fichier(L"empreintes.json");
        const DWORD attributs = GetFileAttributesW(chemin.c_str()), erreur = attributs == INVALID_FILE_ATTRIBUTES ? GetLastError() : 0;
        const bool present = erreur != ERROR_FILE_NOT_FOUND && erreur != ERROR_PATH_NOT_FOUND;
        if (present) tsc_garde_lire_empreintes(impl_->g, empreintes.data(), empreintes.size());
    }
    if (impl_->demarree) impl_->noter("demarrage", "ce PC", nullptr, nullptr);
}

void Garde::arreter() {
    {
        std::lock_guard lock(impl_->mutex);
        if (impl_->arret) return;
        impl_->arret = true;
        if (impl_->demarree) impl_->noter("arret", "ce PC", nullptr, nullptr);
    }
    impl_->cv.notify_all();
}

std::optional<GardeRefus> Garde::filtrer(const Appelant& qui, const std::string& methode, const std::string& chemin) {
    auto impl = impl_;
    std::unique_lock lock(impl->mutex);
    impl->recharger();
    if (!impl->demarree || impl->arret) return GardeRefus{503, tsc_t("The host is starting or stopping.", "L'hôte démarre ou s'arrête.")};
    const tsc_appelant_t appelant{qui.ip.c_str(), qui.nom.c_str(), qui.id.c_str(), qui.reseauLocal};
    const tsc_decision_t d = tsc_garde_examiner(impl->g, Impl::maintenant(), &appelant, methode.c_str(), chemin.c_str());
    impl->sauverEmpreintes();
    if (d.verdict == TSC_LAISSER) return std::nullopt;
    if (d.verdict != TSC_ATTENDRE) return GardeRefus{d.statut, d.message ? d.message : ""};
    if (d.demander && impl->demander) {
        const std::string ip = qui.ip, nom = d.nom;
        const bool controle = d.controle;
        auto demander = impl->demander;
        lock.unlock();                          // la fenêtre peut répondre tout de suite
        demander(nom, ip, controle, [impl, ip](std::optional<bool> reponse) {
            {
                std::lock_guard l(impl->mutex);
                if (impl->arret) return;
                if (reponse) tsc_garde_repondre(impl->g, Impl::maintenant(), ip.c_str(), *reponse, "fenêtre");
                else tsc_garde_sans_reponse(impl->g, Impl::maintenant(), ip.c_str());
            }
            impl->cv.notify_all();
        }, [impl, ip] {
            std::lock_guard l(impl->mutex);
            return !impl->arret && tsc_garde_etat(impl->g, Impl::maintenant(), ip.c_str()) == TSC_EN_ATTENTE;
        });
        lock.lock();
    }
    // Un appareil ne peut pas occuper tout l'hôte à attendre : « couper » et « accepter » doivent toujours passer.
    int& attentes = impl->attentes[qui.ip];
    if (attentes >= 6) return GardeRefus{503, tsc_t("A request is already waiting on the computer.", "Demande déjà en attente sur le PC.")};
    ++attentes;
    struct Fin {
        std::map<std::string, int>& m; std::string ip;
        ~Fin() { if (--m[ip] <= 0) m.erase(ip); }      // verrou tenu : détruit avant lui
    } fin{impl->attentes, qui.ip};
    tsc_etat_t etat = TSC_EN_ATTENTE;
    // La garde ferme elle-même une demande dépassée ; on regarde au moins deux fois par seconde.
    while (!impl->arret && (etat = tsc_garde_etat(impl->g, Impl::maintenant(), qui.ip.c_str())) == TSC_EN_ATTENTE) {
        impl->cv.wait_for(lock, std::chrono::milliseconds(500));
    }
    if (impl->arret) return GardeRefus{503, tsc_t("The host is stopping.", "L'hôte s'arrête.")};
    if (etat == TSC_ACCORDE) {
        // L'accord a pu être donné pour regarder seulement : cette requête-ci est jugée avec lui.
        const tsc_decision_t apres = tsc_garde_examiner(impl->g, Impl::maintenant(), &appelant, methode.c_str(), chemin.c_str());
        if (apres.verdict == TSC_LAISSER) return std::nullopt;
        if (apres.verdict == TSC_REFUSER) return GardeRefus{apres.statut, apres.message ? apres.message : ""};
    }
    return GardeRefus{403, etat == TSC_REFUSE ? tsc_t("Refused on the computer.", "Accès refusé sur le PC.")
                                              : tsc_t("No answer on the computer. Reload the page to ask again.",
                                                      "Pas de réponse sur le PC. Rechargez la page pour redemander.")};
}

bool Garde::reseauLocal() {
    std::lock_guard lock(impl_->mutex);
    impl_->recharger();
    return tsc_garde_reseau_local(impl_->g);
}

bool Garde::regarderSeulement(const std::string& ip) {
    std::lock_guard lock(impl_->mutex);
    return tsc_garde_regarder_seulement(impl_->g, ip.c_str());
}

std::string Garde::etat() {
    std::lock_guard lock(impl_->mutex);
    impl_->recharger();
    char* json = tsc_garde_etat_json(impl_->g, Impl::maintenant());
    std::string out = json ? json : "{}";
    tsc_liberer(json);
    return out;
}

int Garde::decider(const std::string& nom, bool accepter, int minutes, bool regarder) {
    int n = 0;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->recharger();
        const tsc_accord_t accord{minutes, regarder};
        n = accepter ? tsc_garde_accorder_nom(impl_->g, Impl::maintenant(), nom.c_str(), &accord, "commande")
                     : tsc_garde_repondre_nom(impl_->g, Impl::maintenant(), nom.c_str(), false, "commande");
    }
    impl_->cv.notify_all();
    return n;
}

Garde::Changement Garde::changer(const std::string& nom, const std::string& action, const std::optional<std::vector<tsc_pair_t>>& pairs) {
    tsc_changement_t res = TSC_CHG_ILLISIBLE;
    bool ecrit = true;
    {
        std::lock_guard lock(impl_->mutex);
        if (!impl_->demarree || impl_->arret) return {false, tsc_t("The host is starting or stopping.", "L'hôte démarre ou s'arrête.")};
        impl_->recharger();      // crée le fichier s'il manque
        const std::wstring chemin = impl_->fichier(L"garde.json"), empreintes = impl_->fichier(L"empreintes.json");
        const std::string avant = lire(chemin), connues = lire(empreintes);
        const bool presentes = fs::exists(empreintes);
        char* apres = tsc_liste_changer(avant.c_str(), presentes ? connues.c_str() : nullptr, pairs ? pairs->data() : nullptr, pairs ? pairs->size() : 0,
                                        nom.c_str(), action.c_str(), &res);
        if (apres) {
            const std::string texte = apres;
            tsc_liste_liberer(apres);
            ecrit = fs::writeFileAtomicExclusive(chemin, L"garde", texte.data(), texte.size());
            if (ecrit) {
                const char* detail = nullptr;
                const char* evenement = tsc_changement_evenement(action.c_str(), &detail);
                impl_->noter(evenement, nom.c_str(), nullptr, detail);
                impl_->dateReglages = 0;
                impl_->recharger();
            }
        }
    }
    impl_->cv.notify_all();
    if (!ecrit) return {false, tsc_t("Cannot write garde.json.", "Impossible d'écrire garde.json.")};
    char message[256];
    tsc_changement_message(res, nom.c_str(), action.c_str(), message, sizeof(message));
    return {res == TSC_CHG_FAIT, message};
}

std::string Garde::liste(const std::optional<std::vector<tsc_pair_t>>& pairs) {
    std::lock_guard lock(impl_->mutex);
    impl_->recharger();
    const std::string reglages = lire(impl_->fichier(L"garde.json"));
    char* json = tsc_liste_json(reglages.c_str(), pairs ? pairs->data() : nullptr, pairs ? pairs->size() : 0);
    std::string out = json ? json : "{\"appareils\":[]}";
    tsc_liste_liberer(json);
    return out;
}

std::string Garde::historique(size_t max) {
    std::string journal;
    {
        std::lock_guard lock(impl_->mutex);
        if (impl_->demarree) journal = lire(impl_->fichier(L"journal.jsonl"), kMaxJournal, true);
    }
    char* json = tsc_historique_json(journal.c_str(), max);
    std::string out = json ? json : "{\"evenements\":[]}";
    tsc_liste_liberer(json);
    return out;
}

void Garde::couper(int sessionsFermees) {
    {
        std::lock_guard lock(impl_->mutex);
        tsc_garde_couper(impl_->g, Impl::maintenant(), sessionsFermees);
    }
    impl_->cv.notify_all();
}

void Garde::tour(const std::vector<std::string>& ips) {
    std::vector<const char*> p;
    p.reserve(ips.size());
    for (const auto& ip : ips) p.push_back(ip.c_str());
    Montrer montrer;
    std::vector<std::string> noms;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->recharger();
        tsc_garde_tour(impl_->g, Impl::maintenant(), p.data(), static_cast<int>(p.size()));
        if (impl_->sessionsChangees) {
            impl_->sessionsChangees = false;
            montrer = impl_->montrer;
            noms = impl_->enSession;
        }
    }
    impl_->cv.notify_all();
    if (montrer) montrer(noms);
}

std::vector<std::string> Garde::aFermer(const std::vector<std::string>& ips) {
    std::vector<std::string> out;
    std::lock_guard lock(impl_->mutex);
    for (const auto& ip : ips) {
        if (tsc_garde_session_permise(impl_->g, ip.c_str()) || std::find(out.begin(), out.end(), ip) != out.end()) continue;
        tsc_garde_noter_arret(impl_->g, ip.c_str());
        out.push_back(ip);
    }
    return out;
}
} // namespace tv
