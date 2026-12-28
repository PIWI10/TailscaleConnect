#include "Host.h"
#include "TsGarde.h"
#include "TsLangue.h"
#include <windows.h>
#include <roapi.h>
#include <atomic>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>
// TailscaleConnect : les vraies fenêtres de la garde, commandées ligne par ligne (test_fenetres.py).
static std::atomic_bool attendue = false;
static int essaiFenetres() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto demander = tv::fenetreDemande();
    auto montrer = tv::bandeauSession([] { std::cout << "couper" << std::endl; });
    std::string ligne;
    while (std::getline(std::cin, ligne)) {
        if (ligne == "demande") {
            attendue = true;
            demander("telephone", "100.64.0.9", true, [](std::optional<bool> r) {
                std::cout << (!r ? "rien" : *r ? "oui" : "non") << std::endl;
            }, [] { return attendue.load(); });
        } else if (ligne == "repondu") {
            attendue = false;
        } else if (ligne == "session") montrer({"telephone", "tablette"});
        else if (ligne == "fin") montrer({});
        else break;
    }
    tv::fermerBandeauSession();
    return 0;
}
int wmain(int argc, wchar_t** argv) {
    tv::choisirLangue();
    if (argc == 2 && std::wstring_view(argv[1]) == L"--fenetres") return essaiFenetres();
    if (argc != 3 && argc != 4 && argc != 6) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RoInitialize(RO_INIT_MULTITHREADED);
    std::atomic_bool quitting = false;
    tv::HostTestOptions options;
    options.webDirOverride = argv[1];
    options.transferDirectory = argv[2];
    if (argc >= 4) options.localKeyPath = argv[3];
    if (argc == 6) {        // TailscaleConnect : tailnet inventé et dossier de garde.json (test_garde.py)
        std::ifstream f(argv[4], std::ios::binary);
        options.tailnet.assign(std::istreambuf_iterator<char>(f), {});
        options.gardeDossier = argv[5];
    }
    options.listening = [](int port) { std::cout << port << std::endl; };
    std::thread input([&] { std::string line; std::getline(std::cin, line); quitting = true; });
    std::string err;
    if (!tv::serve(true, quitting, nullptr, nullptr, &options, &err)) {
        std::cerr << err << std::endl;
        std::exit(1);
    }
    input.join();
    RoUninitialize();
}
