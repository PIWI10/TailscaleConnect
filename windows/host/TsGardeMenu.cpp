#include "TsGardeMenu.h"
#include "TsLangue.h"
#include "Json.h"

namespace tv {
namespace {
constexpr UINT kPremiere = 1000;

// Dans un menu, « & » souligne la lettre suivante et une tabulation sépare le raccourci : un nom d'appareil n'a ni l'un ni l'autre.
std::wstring texteDeMenu(const std::string& s) {
    std::wstring out;
    for (wchar_t c : i18n::toWide(s)) {
        if (c < 0x20) continue;
        out += c;
        if (c == L'&') out += c;
        if (out.size() > 90) break;
    }
    return out;
}
void ligne(HMENU m, const std::wstring& texte, UINT id = 0, bool cochee = false) {
    AppendMenuW(m, MF_STRING | (id ? 0u : MF_GRAYED) | (cochee ? MF_CHECKED : 0u), id, texte.c_str());
}
void sousMenu(HMENU m, HMENU sous, const std::wstring& texte) {
    AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sous), texte.c_str());      // détruit avec son parent
}
} // namespace

UINT MenuGarde::entree(std::string nom, std::string action) {
    entrees_.push_back({std::move(nom), std::move(action)});
    return kPremiere + static_cast<UINT>(entrees_.size()) - 1;
}

void MenuGarde::ajouter(HMENU menu) {
    entrees_.clear();
    const auto liste = JsonDoc::parse(api_(L"GET", L"/api/tailscaleconnect/liste", {}));
    if (!liste.isObject()) return;
    const auto historique = JsonDoc::parse(api_(L"GET", L"/api/tailscaleconnect/historique", {}));

    HMENU appareils = CreatePopupMenu(), nouveaux = CreatePopupMenu();
    int n = 0, m = 0;
    liste.root()["appareils"].forEachArray([&](JsonVal a) {
        const std::string nom = a.str("nom");
        const bool ok = a.boolean("autorise", false), controle = a.boolean("controle", false), toujours = a.boolean("sans_demander", false);
        if (nom.empty() || (ok ? n : m) >= 40) return;
        HMENU choix = CreatePopupMenu();
        ligne(choix, texte("Sees and controls this computer", "Voit et contrôle ce PC"), entree(nom, "autoriser"), ok && controle);
        ligne(choix, texte("Watches only", "Regarde seulement"), entree(nom, "regarder"), ok && !controle);
        if (!ok) {
            ++m;
            sousMenu(nouveaux, choix, texteDeMenu(nom) + (a.boolean("en_ligne", false) ? L"" : texte("  (offline)", "  (hors ligne)")));
            return;
        }
        ++n;
        if (_strnicmp(nom.c_str(), "lan-", 4) != 0) {
            AppendMenuW(choix, MF_SEPARATOR, 0, nullptr);
            ligne(choix, texte("Always accept, without asking", "Toujours accepter, sans demander"), entree(nom, toujours ? "demander" : "toujours"), toujours);
        }
        AppendMenuW(choix, MF_SEPARATOR, 0, nullptr);
        ligne(choix, texte("Remove from the list", "Retirer de la liste"), entree(nom, "retirer"));
        sousMenu(appareils, choix, texteDeMenu(nom) + (controle ? texte("  :  sees and controls", "  :  voit et contrôle") : texte("  :  watches only", "  :  regarde seulement"))
                                         + (toujours ? texte(", without asking", ", sans demander") : std::wstring()));
    });
    if (!n) ligne(appareils, texte("No device allowed yet", "Aucun appareil autorisé"));
    AppendMenuW(appareils, MF_SEPARATOR, 0, nullptr);
    if (!m) ligne(nouveaux, texte("No other device found. Is Tailscale connected?", "Aucun autre appareil trouvé. Tailscale est-il connecté ?"));
    sousMenu(appareils, nouveaux, texte("Allow a device", "Autoriser un appareil"));
    sousMenu(menu, appareils, texte("Devices", "Appareils"));

    HMENU faits = CreatePopupMenu();
    int f = 0;
    if (historique.isObject()) historique.root()["evenements"].forEachArray([&](JsonVal e) {
        char date[32];
        if (f >= 15 || !tsc_date_montree(e.str("quand").c_str(), date, sizeof(date))[0]) return;
        ++f;
        ligne(faits, texteDeMenu(std::string(date) + "   " + e.str("appareil") + tsc_t(": ", " : ") + e.str("texte") +
                                 (e.boolean("en_cours", false) ? tsc_t(", right now", ", en ce moment") : "")));
    });
    if (!f) ligne(faits, texte("Nothing yet", "Rien pour l'instant"));
    sousMenu(menu, faits, texte("History", "Historique"));
    ligne(menu, texte("Disconnect everyone", "Tout couper"), entree({}, "couper"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
}

bool MenuGarde::choisir(UINT id, std::wstring& message) {
    if (id < kPremiere || id - kPremiere >= entrees_.size()) return false;
    const Entree e = entrees_[id - kPremiere];
    if (e.action == "couper") {
        if (api_(L"POST", L"/api/tailscaleconnect/couper", "{}").empty()) message = texte("TailscaleConnect is not answering: nobody was disconnected.", "TailscaleConnect ne répond pas : rien n'a été coupé.");
        return true;
    }
    auto corps = MutJsonDoc::object();
    corps.root().set("appareil", e.nom).set("action", e.action);
    const auto r = JsonDoc::parse(api_(L"POST", L"/api/tailscaleconnect/appareil", corps.dump()));
    if (!r.isObject()) message = texte("TailscaleConnect is not answering: nothing was changed.", "TailscaleConnect ne répond pas : rien n'a été changé.");
    else if (!r.root().boolean("fait", false)) message = i18n::toWide(r.root().str("message"));
    return true;
}
} // namespace tv
