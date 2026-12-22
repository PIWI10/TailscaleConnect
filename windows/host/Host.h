#pragma once
#include <atomic>
#include <functional>
#include <string>
namespace tv {
// Explicit fixture options are honored only by serve(test=true).
struct HostTestOptions {
    int port = 0;
    std::wstring webDirOverride;
    std::wstring transferDirectory;
    std::wstring localKeyPath;
    // TailscaleConnect : tailnet inventé (tableau JSON {"ip","dns","id"}) et dossier de garde.json. Le programme installé
    // appelle toujours serve(false, …), qui ignore ces options.
    std::string tailnet;
    std::wstring gardeDossier;
    std::function<void(int)> listening;
};
bool serve(bool test, std::atomic_bool& quitting, void* fixtureWindow = nullptr, const char* testOutput = nullptr,
           const HostTestOptions* options = nullptr, std::string* errOut = nullptr);
}
