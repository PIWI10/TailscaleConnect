#pragma once
// TailscaleConnect : nos textes, en anglais ou en français selon Windows (shared/tsconnect/tsc_langue.h).
#include <string>
#include "I18n.h"
#include "tsc_langue.h"

namespace tv {
// À appeler au démarrage, avant tout texte. TSCONNECT_LANGUE (essais) passe devant la langue de Windows.
void choisirLangue();
// Un texte dans la langue choisie, pour les fenêtres et les menus.
inline std::wstring texte(const char* en, const char* fr) { return i18n::toWide(tsc_t(en, fr)); }
} // namespace tv
