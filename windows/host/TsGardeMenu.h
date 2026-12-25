#pragma once
// TailscaleConnect : la liste des appareils et l'historique dans le menu de l'icône.
#include <windows.h>
#include <functional>
#include <string>
#include <vector>

namespace tv {
class MenuGarde {
public:
    // Appelle une route locale de l'hôte ; texte vide si elle ne répond pas.
    using Api = std::function<std::string(const wchar_t* methode, const wchar_t* chemin, const std::string& corps)>;
    explicit MenuGarde(Api api) : api_(std::move(api)) {}
    // Ajoute « Appareils », « Historique » et « Tout couper ». Rien si l'hôte ne répond pas.
    void ajouter(HMENU menu);
    // Exécute l'entrée choisie. Faux si elle n'est pas à lui ; `message` : ce qu'il faut dire à l'utilisateur, en cas de refus.
    bool choisir(UINT id, std::wstring& message);

private:
    struct Entree { std::string nom, action; };
    UINT entree(std::string nom, std::string action);
    Api api_;
    std::vector<Entree> entrees_;
};
} // namespace tv
