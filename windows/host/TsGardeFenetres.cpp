// TailscaleConnect : ce que l'utilisateur voit sous Windows. La demande d'accès (Oui / Non), et un bandeau rouge
// toujours visible pendant une session, qui coupe tout quand on clique dessus.
#include "TsGarde.h"
#include "TsLangue.h"
#include <windows.h>
#include <windowsx.h>
#include <atomic>
#include <mutex>
#include <string_view>
#include <thread>

namespace tv {
namespace {
constexpr DWORD kDelaiMs = 50000;
constexpr int kExpiree = 32000;                 // retour de MessageBoxTimeoutW une fois le délai passé
using MessageBoxTimeoutFn = int(WINAPI*)(HWND, LPCWSTR, LPCWSTR, UINT, WORD, DWORD);

std::mutex gBandeau;
HWND gFenetre = nullptr;
std::wstring gTexte;
std::function<void()> gCouper;
constexpr UINT kMajTexte = WM_APP + 1;

void placer(HWND w) {
    HDC dc = GetDC(w);
    HFONT police = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HGDIOBJ avant = SelectObject(dc, police);
    std::wstring texte;
    { std::lock_guard l(gBandeau); texte = gTexte; }
    SIZE t{};
    GetTextExtentPoint32W(dc, texte.c_str(), static_cast<int>(texte.size()), &t);
    SelectObject(dc, avant);
    ReleaseDC(w, dc);
    const int largeur = t.cx + 32, hauteur = t.cy + 14;
    SetWindowPos(w, HWND_TOPMOST, (GetSystemMetrics(SM_CXSCREEN) - largeur) / 2, 0, largeur, hauteur,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(w, nullptr, TRUE);
}

LRESULT CALLBACK bandeau(HWND w, UINT m, WPARAM p, LPARAM l) {
    switch (m) {
    case kMajTexte: placer(w); return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONUP: {
        std::function<void()> couper;
        { std::lock_guard g(gBandeau); couper = gCouper; }
        // Hors de ce fil : couper ferme les sessions, puis ce bandeau.
        if (couper) std::thread(std::move(couper)).detach();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(w, &ps);
        RECT r{};
        GetClientRect(w, &r);
        HBRUSH fond = CreateSolidBrush(RGB(0xe5, 0x48, 0x4d));
        FillRect(dc, &r, fond);
        DeleteObject(fond);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        HGDIOBJ avant = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        std::wstring texte;
        { std::lock_guard g(gBandeau); texte = gTexte; }
        DrawTextW(dc, texte.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, avant);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, p, l);
}

void filBandeau() {
    static const wchar_t* const kClasse = L"TailscaleConnectBandeau";
    WNDCLASSW wc{};
    wc.lpfnWndProc = bandeau;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClasse;
    RegisterClassW(&wc);                        // déjà enregistrée la deuxième fois : sans importance
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClasse, L"TailscaleConnect", WS_POPUP,
                             0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return;
    bool encore = false;
    {
        std::lock_guard l(gBandeau);
        encore = !gTexte.empty() && !gFenetre;
        if (encore) gFenetre = w;
    }
    if (!encore) { DestroyWindow(w); return; }
    placer(w);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    std::lock_guard l(gBandeau);
    if (gFenetre == w) gFenetre = nullptr;
}
} // namespace

// La demande de ce fil, si on y a déjà répondu ailleurs (`tailremote accepter`) : la fenêtre n'a plus rien à demander.
static thread_local const std::function<bool()>* tAttendue = nullptr;
static void CALLBACK fermerSiRepondue(HWND, UINT, UINT_PTR, DWORD) {
    if (!tAttendue || !*tAttendue || (*tAttendue)()) return;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM) -> BOOL {
        wchar_t classe[16]{};
        if (GetClassNameW(w, classe, 16) && std::wstring_view(classe) == L"#32770") EndDialog(w, kExpiree);
        return TRUE;
    }, 0);
}

// Une boîte Oui / Non répond aussi à la lettre seule (« o » : Oui). Quelqu'un en train d'écrire accepterait sans le vouloir : les
// lettres n'ont aucun effet, et le clavier entier est ignoré pendant la première seconde.
static thread_local ULONGLONG tOuverte = 0;
static LRESULT CALLBACK ignorerLettres(int code, WPARAM w, LPARAM l) {
    if (code == MSGF_DIALOGBOX) {
        const MSG& m = *reinterpret_cast<const MSG*>(l);
        const bool clavier = m.message >= WM_KEYFIRST && m.message <= WM_KEYLAST;
        const bool lettre = (m.message == WM_CHAR || m.message == WM_SYSCHAR) && m.wParam > 0x20;
        const bool touche = (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) && m.wParam >= '0' && m.wParam <= 'Z';
        if (clavier && (lettre || touche || GetTickCount64() - tOuverte < 1000)) return 1;
    }
    return CallNextHookEx(nullptr, code, w, l);
}

Garde::Demander fenetreDemande() {
    return [](const std::string& nom, const std::string& ip, bool controle, Garde::Repondre repondre, std::function<bool()> attendue) {
        std::thread([nom, ip, controle, repondre = std::move(repondre), attendue = std::move(attendue)] {
            const std::wstring question = i18n::toWide(nom) + L" (" + i18n::toWide(ip) + L")\n" +
                (controle ? texte("wants to see and control this computer.", "veut voir et contrôler ce PC.")
                          : texte("wants to see this computer (without controlling it).", "veut voir ce PC (sans le contrôler).")) +
                L"\n\n" + texte("Accept?", "Accepter ?");
            const std::wstring titre = texte("TailscaleConnect: access request", "TailscaleConnect : demande d'accès");
            // « Non » par défaut : une touche Entrée ou Espace tapée au même moment ne doit ouvrir à personne.
            const UINT style = MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND;
            const auto avecDelai = reinterpret_cast<MessageBoxTimeoutFn>(
                reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "MessageBoxTimeoutW")));
            // MB_TOPMOST ne suffit pas : pour un programme en arrière-plan, Windows l'ignore sans le dire et la demande s'ouvre
            // derrière la fenêtre active. Une boîte dont la propriétaire est née au premier plan y reste (test_fenetres.py).
            HWND proprietaire = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP,
                                                GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2, 1, 1,
                                                nullptr, nullptr, nullptr, nullptr);
            tAttendue = &attendue;
            const UINT_PTR minuteur = SetTimer(nullptr, 0, 400, fermerSiRepondue);
            tOuverte = GetTickCount64();
            const HHOOK lettres = SetWindowsHookExW(WH_MSGFILTER, ignorerLettres, nullptr, GetCurrentThreadId());
            const int r = avecDelai ? avecDelai(proprietaire, question.c_str(), titre.c_str(), style, 0, kDelaiMs)
                                    : MessageBoxW(proprietaire, question.c_str(), titre.c_str(), style);
            KillTimer(nullptr, minuteur);
            if (lettres) UnhookWindowsHookEx(lettres);
            tAttendue = nullptr;
            if (proprietaire) DestroyWindow(proprietaire);
            // Fenêtre impossible (0) : la demande reste ouverte pour la commande, jusqu'à son délai.
            if (r == IDYES) repondre(true);
            else if (r == IDNO) repondre(false);
            else if (r == kExpiree) repondre(std::nullopt);
        }).detach();
    };
}

Garde::Montrer bandeauSession(std::function<void()> couper) {
    {
        std::lock_guard l(gBandeau);
        gCouper = std::move(couper);
    }
    return [](const std::vector<std::string>& noms) {
        if (noms.empty()) {
            HWND w = nullptr;
            { std::lock_guard l(gBandeau); gTexte.clear(); w = gFenetre; }
            if (w) PostMessageW(w, WM_CLOSE, 0, 0);
            return;
        }
        std::wstring qui;
        for (const auto& n : noms) qui += (qui.empty() ? L"" : L", ") + i18n::toWide(n);
        HWND w = nullptr;
        {
            std::lock_guard l(gBandeau);
            gTexte = qui + (noms.size() > 1 ? texte(" are connected to this computer", " sont connectés à ce PC")
                                            : texte(" is connected to this computer", " est connecté à ce PC")) +
                     texte("  ·  click here to disconnect everyone", "  ·  cliquer ici pour tout couper");
            w = gFenetre;
        }
        if (w) PostMessageW(w, kMajTexte, 0, 0);
        else std::thread(filBandeau).detach();
    };
}

void fermerBandeauSession() {
    HWND w = nullptr;
    {
        std::lock_guard l(gBandeau);
        gTexte.clear();
        gCouper = nullptr;
        w = gFenetre;
    }
    if (w) PostMessageW(w, WM_CLOSE, 0, 0);
}
} // namespace tv
