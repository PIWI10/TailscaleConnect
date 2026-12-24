#pragma once
// TailscaleConnect : la touche qui donne un caractère dans la disposition de la fenêtre active. Taper avec de vraies touches évite
// les événements « Unicode » de Windows, que certaines applis (Bloc-notes de Windows 11) mélangent quand ils arrivent en rafale.
#include <windows.h>
#include <cstdint>

struct TsFrappe {
    uint8_t touche = 0;      // code de touche, bit 7 : touche étendue
    bool maj = false;
    bool altGr = false;
};

// Faux si le caractère n'a pas de touche simple (emoji, touche morte, œ…) : l'appelant l'envoie alors en Unicode.
inline bool tsFrappe(wchar_t c, HKL disposition, TsFrappe& f) {
    if (c < 0x20 || c == 0x7f || (c >= 0xD800 && c <= 0xDFFF)) return false;
    const SHORT r = VkKeyScanExW(c, disposition);
    const int vk = r & 0xff, etat = (r >> 8) & 0xff;
    if (r == -1 || (etat != 0 && etat != 1 && etat != 6 && etat != 7)) return false;
    const UINT code = MapVirtualKeyExW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX, disposition);
    if (code == 0 || (code & 0xff) == 0 || (code & 0xff) > 0x7f || (code >> 8) == 0xe1) return false;
    // Une touche morte (^, ¨, ~) attendrait la lettre suivante. L'essai ne change pas l'état du clavier (drapeau 4, Windows 10 1607).
    BYTE clavier[256]{};
    if (etat & 1) clavier[VK_SHIFT] = 0x80;
    if (etat & 4) clavier[VK_CONTROL] = clavier[VK_MENU] = 0x80;
    wchar_t sortie[8]{};
    if (ToUnicodeEx(static_cast<UINT>(vk), code & 0xff, clavier, sortie, 8, 4, disposition) != 1 || sortie[0] != c) return false;
    f.touche = static_cast<uint8_t>((code & 0x7f) | ((code >> 8) == 0xe0 ? 0x80 : 0));
    f.maj = (etat & 1) != 0;
    f.altGr = (etat & 4) != 0;
    return true;
}
