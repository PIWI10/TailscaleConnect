#pragma once
#include <windows.h>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string_view>
#include <thread>
#include <vector>

namespace tv {
class Input {
public:
    using InputSink = void (*)(void* ctx, UINT count, const INPUT* events);

    explicit Input(RECT bounds, InputSink sink = nullptr, void* sinkCtx = nullptr)
        : bounds_(bounds), sink_(sink), sinkCtx_(sinkCtx) {}
    ~Input() { fermerFile(); }
    // Reposé avant chaque caractère : le droit a pu être retiré pendant un long texte.
    void interdire(std::function<bool()> interdit) { interdit_ = std::move(interdit); }
    void essayerLaFile() { fileEssayee_ = true; }      // tests : passer par le fil même avec un récepteur factice
    bool fileOccupee() { std::lock_guard file(mutexFile_); return filActif_; }
    void setBounds(RECT bounds) { std::lock_guard lock(mutex_); bounds_ = bounds; }
    void receiveBinary(const uint8_t* data, size_t len);
    void release();
    void close();
private:
    // TailscaleConnect : le texte se tape à la vitesse que les applis supportent, dans un fil à part ; les touches et les clics
    // arrivés entre-temps attendent leur tour.
    void traiter(const uint8_t* data, size_t len);
    void taperTexte(const uint8_t* data, size_t len);
    void viderFile();
    void fermerFile();
    std::mutex mutexFile_;
    std::deque<std::vector<uint8_t>> file_;
    std::thread fil_;
    bool filActif_ = false;
    bool fileFermee_ = false;
    bool fileEssayee_ = false;
    std::function<bool()> interdit_;

    void sendInputs(UINT count, INPUT* events);
    void mouse(DWORD flags, LONG x = 0, LONG y = 0, DWORD data = 0);
    void mouseButton(uint8_t button, bool down);
    void sendKey(uint8_t encoded, bool up);
    bool isKeyHeld(uint8_t encoded) const;
    void releaseMagnifyCtrl();
    void handleKey(std::string_view code, bool down);
    void handleWheel(double dxRaw, double dyRaw);
    void handleMagnify(uint8_t phase, bool hasPos, double x, double y, double amount);
    void releaseLocked();

    RECT bounds_;
    InputSink sink_ = nullptr;
    void* sinkCtx_ = nullptr;
    std::mutex mutex_;
    uint64_t keys_[4]{};
    uint8_t buttons_ = 0;
    uint32_t lastPointerSeq_ = 0;
    bool hasPointerSeq_ = false;
    bool closed_ = false;
    double wheelX_ = 0.0;
    double wheelY_ = 0.0;
    bool magnifyActive_ = false;
    bool magnifySynthCtrl_ = false;
    double magnifyAccum_ = 0.0;
};
}
