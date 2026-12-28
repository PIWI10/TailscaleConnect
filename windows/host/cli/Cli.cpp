#include "Cli.h"
#include "CliInternal.h"
#include "DirectNetwork.h"
#include "HttpClient.h"
#include "I18n.h"
#include "SettingsStore.h"
#include "Tailnet.h"
#include "TsLangue.h"
#include "WakeOnLAN.h"
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#include <charconv>
#include <cstdio>

namespace tv {
namespace {
using cli::fail;
using cli::fetchStatus;

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

void attachParentConsoleIfNeeded() {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    auto isRedirected = [](HANDLE h) {
        if (!h || h == INVALID_HANDLE_VALUE) return false;
        DWORD t = GetFileType(h);
        return t == FILE_TYPE_PIPE || t == FILE_TYPE_DISK;
    };
    const bool outRedir = isRedirected(out);
    const bool errRedir = isRedirected(err);
    if (outRedir && errRedir) return;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        if (!outRedir) freopen_s(&f, "CONOUT$", "w", stdout);
        if (!errRedir) freopen_s(&f, "CONOUT$", "w", stderr);
    }
}

struct HttpResult {
    DWORD status = 0;
    DWORD winHttpError = 0;
    std::string body;
};

bool isHostNotRunningError(DWORD err) {
    return err == ERROR_WINHTTP_CANNOT_CONNECT;
}

HttpResult localApi(const wchar_t* method, const wchar_t* path, const std::string& body = {}, int receiveTimeoutMs = 3000) {
    std::wstring headers = body.empty()
        ? L"Origin: http://127.0.0.1:17581\r\n"
        : L"Origin: http://127.0.0.1:17581\r\nContent-Type: application/json\r\n";
    if (const std::string localKey = settings::readLocalKey(); !localKey.empty()) {
        headers += settings::kLocalKeyHeaderW;
        headers += L": ";
        headers += i18n::toWide(localKey);
        headers += L"\r\n";
    }
    tv::http::RequestOptions opts;
    opts.method = method;
    opts.path = path;
    opts.headers = headers.c_str();
    opts.body = body;
    opts.maxBytes = 1024 * 1024;
    auto resp = tv::http::requestDirect(L"127.0.0.1", 17581, opts, 1500, 1500, 2000, receiveTimeoutMs);
    HttpResult res;
    res.status = resp.status;
    res.winHttpError = resp.winHttpError;
    res.body = std::move(resp.body);
    return res;
}

void printHelp() {
    std::fputs(
        "TailscaleConnect - Remote desktop over Tailscale\n"
        "\n"
        "Usage:\n"
        "  tailscaleconnect                         Open the TailscaleConnect desktop window\n"
        "  tailscaleconnect start [--headless]      Launch host in background and wait until ready\n"
        "  tailscaleconnect stop                    Stop the running TailscaleConnect host\n"
        "  tailscaleconnect status                  Show host status, URL, displays, and online peers\n"
        "  tailscaleconnect url                     Print this device's HTTPS remote desktop URL\n",
        stdout);
    std::fputs(tsc_t(
        "  tailscaleconnect guard [--json]          Allowed devices, requests, sessions\n"
        "  tailscaleconnect accept|refuse <name>    Answer an access request\n"
        "                                     accept: [--minutes N] [--watch] | --always\n"
        "  tailscaleconnect devices | history       The devices of your tailnet, the latest connections [--json]\n"
        "  tailscaleconnect allow <name>            Allow a device [--watch: without touching anything]\n"
        "  tailscaleconnect remove <name>           Remove it, and close its session\n"
        "  tailscaleconnect always|ask <name>       Stop asking on this computer for it, or ask again\n"
        "  tailscaleconnect disconnect              Close every session right now\n",
        "  tailscaleconnect garde [--json]          Appareils autorisés, demandes, sessions\n"
        "  tailscaleconnect accepter|refuser <nom>  Répondre à une demande d'accès\n"
        "                                     accepter : [--duree minutes] [--regarder] | --toujours\n"
        "  tailscaleconnect liste | historique      Les appareils de ton tailnet, les dernières connexions [--json]\n"
        "  tailscaleconnect autoriser <nom>         Ajouter un appareil [--regarder : sans rien toucher]\n"
        "  tailscaleconnect retirer <nom>           Le retirer, et fermer sa session\n"
        "  tailscaleconnect toujours|demander <nom> Ne plus demander l'accord pour lui, ou le redemander\n"
        "  tailscaleconnect couper                  Fermer toutes les sessions tout de suite\n"),
        stdout);
    std::fputs(
        "  tailscaleconnect direct on [--port N]    Enable Direct Network (LAN / VPN) listener\n"
        "  tailscaleconnect direct off              Disable Direct Network listener\n"
        "  tailscaleconnect direct rotate-token     Generate a new Direct Network passcode\n"
        "  tailscaleconnect display add [--width W] [--height H] [--hidpi]\n"
        "                                     Create or resize the virtual display\n"
        "  tailscaleconnect display remove          Remove the virtual display\n"
        "  tailscaleconnect wake <peer|mac>         Send Wake-on-LAN packet to an offline peer or MAC\n"
        "  tailscaleconnect --help                  Show this help message\n"
        "\n"
        "Troubleshooting & agent guide: https://github.com/PIWI10/TailscaleConnect/blob/main/SKILL.md\n",
        stdout);
    std::fflush(stdout);
}

int runUrl() {
    auto status = fetchStatus();
    if (!status) {
        return fail("TailscaleConnect is not running. Run `tailscaleconnect start` first.");
    }
    auto url = status->root().str("url");
    if (url.empty()) {
        auto reason = status->root().str("networkError");
        return fail(reason.empty() ? "Tailscale HTTPS URL is not ready yet." : reason);
    }
    std::fprintf(stdout, "%s\n", url.c_str());
    std::fflush(stdout);
    return 0;
}

int runUpdate() {
    auto checkRes = localApi(L"POST", L"/api/update/check", R"({"manual":true})", 15000);
    if (checkRes.status == 0) {
        if (isHostNotRunningError(checkRes.winHttpError)) {
            return fail("TailscaleConnect is not running. Run `tailscaleconnect start` first.");
        }
        return fail(checkRes.winHttpError == ERROR_WINHTTP_TIMEOUT
                        ? "Timed out waiting for TailscaleConnect host to check for updates."
                        : ("Could not communicate with TailscaleConnect host (WinHTTP error " +
                           std::to_string(checkRes.winHttpError) + ")."));
    }
    auto checkDoc = JsonDoc::parse(checkRes.body);
    if (checkRes.status != 200 || !checkDoc.isObject()) {
        std::string err = checkDoc.isObject() ? checkDoc.root().str("error") : "";
        return fail(err.empty() ? "Could not check for updates." : err);
    }
    auto root = checkDoc.root();
    if (!root.boolean("ok", true)) {
        std::string err = root.str("error");
        return fail(err.empty() ? "Could not check for updates." : err);
    }
    auto updateObj = root["update"];
    std::string current = root.str("currentVersion");
    if (current.empty()) current = updateObj.str("current");
    const bool updateAvailable = root.boolean("updateAvailable", false);
    std::string latest = updateObj.str("available");
    if (!updateAvailable || latest.empty() || latest == current) {
        if (current.empty()) {
            std::fputs("Up to date.\n", stdout);
        } else {
            std::fprintf(stdout, "Up to date (%s).\n", current.c_str());
        }
        std::fflush(stdout);
        return 0;
    }

    auto installRes = localApi(L"POST", L"/api/update/install", {}, 15000);
    if (installRes.status == 0) {
        if (isHostNotRunningError(installRes.winHttpError)) {
            return fail("TailscaleConnect is not running. Run `tailscaleconnect start` first.");
        }
        return fail(installRes.winHttpError == ERROR_WINHTTP_TIMEOUT
                        ? "Timed out waiting for TailscaleConnect host to start update."
                        : ("Could not communicate with TailscaleConnect host (WinHTTP error " +
                           std::to_string(installRes.winHttpError) + ")."));
    }
    auto installDoc = JsonDoc::parse(installRes.body);
    if (installRes.status != 200) {
        std::string err = installDoc.isObject() ? installDoc.root().str("error") : "";
        return fail(err.empty() ? "Could not start update." : err);
    }
    std::fprintf(stdout, "Updating %s -> %s...\n", current.c_str(), latest.c_str());
    std::fflush(stdout);
    return 0;
}

// TailscaleConnect : appareils autorisés, demandes en cours, coupure.
std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return v;
}

// Change la liste par l'hôte : lui seul connaît l'identifiant Tailscale des appareils et écrit garde.json.
int changerAppareil(const std::string& nom, const std::string& action) {
    auto corps = MutJsonDoc::object();
    corps.root().set("appareil", nom).set("action", action);
    auto r = localApi(L"POST", L"/api/tailscaleconnect/appareil", corps.dump());
    auto doc = JsonDoc::parse(r.body);
    if (r.status != 200 || !doc.isObject()) return fail(tsc_t("TailscaleConnect is not running.", "TailscaleConnect ne tourne pas."));
    if (!doc.root().boolean("fait", false)) return fail(doc.root().str("message"));
    std::fprintf(stdout, "%s\n", doc.root().str("message").c_str());
    return 0;
}

int runListe(const std::vector<std::string>& args) {
    const bool historique = args[1] == "historique", json = args.size() == 3 && args[2] == "--json";
    if (args.size() > 2 && !json) return fail(tsc_t("Unknown option: ", "Option inconnue : ") + args[2]);
    auto r = localApi(L"GET", historique ? L"/api/tailscaleconnect/historique" : L"/api/tailscaleconnect/liste");
    auto doc = JsonDoc::parse(r.body);
    if (r.status != 200 || !doc.isObject()) return fail(tsc_t("TailscaleConnect is not running.", "TailscaleConnect ne tourne pas."));
    if (json) {
        std::fprintf(stdout, "%s\n", r.body.c_str());
        return 0;
    }
    if (historique) {
        doc.root()["evenements"].forEachArray([](JsonVal e) {
            const std::string quand = e.str("quand");
            std::fprintf(stdout, "  %.10s %.5s  %-20s %s%s\n", quand.c_str(), quand.size() > 11 ? quand.c_str() + 11 : "", e.str("appareil").c_str(),
                         e.str("texte").c_str(), e.boolean("en_cours", false) ? tsc_t(", right now", ", en ce moment") : "");
        });
        return 0;
    }
    doc.root()["appareils"].forEachArray([](JsonVal a) {
        const bool ok = a.boolean("autorise", false);
        std::fprintf(stdout, "  %-26s %-9s %-10s %s%s\n", a.str("nom").c_str(), a.str("os").c_str(), a.boolean("en_ligne", false) ? tsc_t("online", "en ligne") : tsc_t("offline", "hors ligne"),
                     !ok ? "-" : a.boolean("controle", false) ? tsc_t("allowed", "autorisé") : tsc_t("watch only", "regarder seulement"),
                     ok && a.boolean("sans_demander", false) ? tsc_t(", without asking", ", sans demander") : "");
    });
    return 0;
}

int runGarde(std::vector<std::string> args) {
    args[1] = tsc_commande(args[1].c_str());      // « accept » ou « accepter »
    for (size_t i = 3; i < args.size(); ++i) args[i] = tsc_option(args[i].c_str());
    const std::string& cmd = args[1];
    if (cmd == "liste" || cmd == "historique") return runListe(args);
    if (cmd == "autoriser" || cmd == "retirer" || cmd == "toujours" || cmd == "demander") {
        const bool regarder = cmd == "autoriser" && args.size() == 4 && args[3] == "--regarder";
        if (args.size() < 3 || (args.size() > 3 && !regarder)) return fail(tsc_t("Usage: tailscaleconnect ", "Usage : tailscaleconnect ") + std::string(tsc_commande_montree(cmd.c_str())) +
                                                                                 tsc_t(" <device-name>", " <nom-de-l-appareil>") + (cmd == "autoriser" ? tsc_t(" [--watch]", " [--regarder]") : ""));
        return changerAppareil(args[2], regarder ? "regarder" : cmd);
    }
    if (cmd == "garde") {
        auto r = localApi(L"GET", L"/api/tailscaleconnect/etat");
        auto doc = JsonDoc::parse(r.body);
        if (r.status != 200 || !doc.isObject()) return fail(tsc_t("TailscaleConnect is not running.", "TailscaleConnect ne tourne pas."));
        if (args.size() > 2 && args[2] == "--json") {
            std::fprintf(stdout, "%s\n", r.body.c_str());
            return 0;
        }
        auto root = doc.root();
        std::fprintf(stdout, tsc_t("Ask on this computer: %s\nLocal network: %s\nOpen sessions: %d\nAllowed devices:\n",
                                   "Accord sur le PC : %s\nRéseau local : %s\nSessions en cours : %d\nAppareils autorisés :\n"),
                     root.boolean("accord_sur_le_pc", true) ? tsc_t("yes", "oui") : tsc_t("no", "non"),
                     root.boolean("reseau_local", false) ? tsc_t("open", "autorisé") : tsc_t("closed", "fermé"),
                     static_cast<int>(root.i64("sessions", 0)));
        root["appareils"].forEachArray([](JsonVal a) {
            std::fprintf(stdout, "  - %s%s%s\n", a.str("nom").c_str(), a.boolean("controle", false) ? "" : tsc_t(" (watch only)", " (regarder seulement)"),
                         a.boolean("sans_demander", false) ? tsc_t(" (always accepted)", " (toujours accepté)") : "");
        });
        std::fputs(tsc_t("Devices seen:\n", "Appareils vus :\n"), stdout);
        root["vus"].forEachArray([](JsonVal a) {
            std::fprintf(stdout, tsc_t("  - %s (%s): %s%s%s\n", "  - %s (%s) : %s%s%s\n"), a.str("nom").c_str(), a.str("ip").c_str(),
                         tsc_etat_montre(a.str("etat").c_str()),
                         a.boolean("autorise", false) ? "" : tsc_t(", not on the list", ", pas sur la liste"), a.boolean("connecte", false) ? tsc_t(", connected", ", connecté") : "");
        });
        return 0;
    }
    if (cmd == "couper") {
        auto r = localApi(L"POST", L"/api/tailscaleconnect/couper", "{}");
        if (r.status != 200) return fail(tsc_t("TailscaleConnect is not running.", "TailscaleConnect ne tourne pas."));
        std::fputs(tsc_t("Everyone is disconnected, current approvals are withdrawn.\n",
                         "Tout est coupé, les accords en cours sont retirés.\n"), stdout);
        return 0;
    }
    if (args.size() < 3) return fail(tsc_t("Usage: tailscaleconnect accept|refuse <device-name>", "Usage : tailscaleconnect accepter|refuser <nom-de-l-appareil>"));
    int minutes = 0;
    bool regarder = false, toujours = false;
    for (size_t i = 3; i < args.size(); ++i) {      // une option mal écrite n'accorde pas plus que voulu
        if (cmd == "accepter" && args[i] == "--regarder") regarder = true;
        else if (cmd == "accepter" && args[i] == "--toujours") toujours = true;
        else if (cmd == "accepter" && args[i] == "--duree" && i + 1 < args.size()) {
            const auto m = parseIntStrict(args[++i]);
            if (!m || *m < 1 || *m > 10080) return fail(tsc_t("--minutes: a number of minutes, from 1 to 10080 (7 days).",
                                                                        "--duree : un nombre de minutes, de 1 à 10080 (7 jours)."));
            minutes = *m;
        } else return fail(tsc_t("Unknown option: ", "Option inconnue : ") + args[i]);
    }
    if (toujours && (minutes || regarder)) return fail(tsc_t("--always cannot be combined with --minutes or --watch.",
                                                               "--toujours ne va pas avec --duree ni --regarder."));
    auto corps = MutJsonDoc::object();
    corps.root().set("appareil", args[2]).set("decision", cmd).set("duree_min", static_cast<uint64_t>(minutes)).set("regarder", regarder);
    auto r = localApi(L"POST", L"/api/tailscaleconnect/decision", corps.dump());
    if (r.status != 200) return fail(tsc_t("TailscaleConnect is not running.", "TailscaleConnect ne tourne pas."));
    auto doc = JsonDoc::parse(r.body);
    if (!doc.isObject() || doc.root().i64("appareils_modifies", 0) == 0) return fail(tsc_t("No pending request from this device.", "Aucune demande en cours pour cet appareil."));
    std::fputs(cmd == "accepter" ? tsc_t("Access granted.\n", "Accès accordé.\n") : tsc_t("Access refused.\n", "Accès refusé.\n"), stdout);
    return toujours ? changerAppareil(args[2], "toujours") : 0;
}


std::optional<int> intFlag(const std::string& name, const std::vector<std::string>& args) {
    for (size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == name) {
            return parseIntStrict(args[i + 1]);
        }
    }
    return std::nullopt;
}

int runDirect(const std::vector<std::string>& args) {
    if (args.size() < 3) {
        return fail("Usage: tailscaleconnect direct on [--port N] | off | rotate-token");
    }
    const std::string& action = args[2];
    auto payloadDoc = MutJsonDoc::object();
    std::optional<bool> setEnabled;
    std::optional<int> setPort;
    bool rotateToken = false;
    if (action == "on") {
        setEnabled = true;
        payloadDoc.root().set("enabled", true);
        if (auto port = intFlag("--port", args)) {
            setPort = *port;
            payloadDoc.root().set("port", *port);
        }
    } else if (action == "off") {
        setEnabled = false;
        payloadDoc.root().set("enabled", false);
    } else if (action == "rotate-token") {
        rotateToken = true;
        payloadDoc.root().set("rotateToken", true);
    } else {
        return fail("Unknown direct subcommand: " + action);
    }

    auto res = localApi(L"POST", L"/api/direct", payloadDoc.dump(), 10000);
    if (res.status == 0) {
        if (!isHostNotRunningError(res.winHttpError)) {
            return fail(res.winHttpError == ERROR_WINHTTP_TIMEOUT
                            ? "Timed out waiting for TailscaleConnect host to update Direct Network settings."
                            : ("Could not communicate with TailscaleConnect host (WinHTTP error " +
                               std::to_string(res.winHttpError) + ")."));
        }
        DirectConfig cfg = loadDirectConfig();
        if (setEnabled) cfg.enabled = *setEnabled;
        if (setPort) {
            if (!isValidDirectPort(*setPort))
                return fail("Direct port must be between 1024 and 65535 (excluding 7443 and 17581).");
            cfg.port = static_cast<uint16_t>(*setPort);
        }
        if (rotateToken || (cfg.enabled && cfg.token.empty())) {
            std::string tokErr;
            cfg.token = generateDirectToken(&tokErr);
            if (cfg.token.empty()) return fail(tokErr.empty() ? "Failed to generate random token" : tokErr);
        }
        std::string saveErr;
        if (!saveDirectConfig(cfg, &saveErr)) {
            return fail(saveErr.empty() ? "Could not save Direct Network settings." : saveErr);
        }
        std::fprintf(stdout, "Direct:   %s (port %d; starts on next `tailscaleconnect start`)\n",
                     cfg.enabled ? "enabled" : "disabled", cfg.port);
        if (cfg.enabled && !cfg.token.empty()) {
            auto ifaces = listDirectInterfaces();
            if (!ifaces.empty()) {
                std::fputs("URLs:\n", stdout);
                for (const auto& iface : ifaces) {
                    auto u = directShareURL(iface.address, cfg.port, cfg.token);
                    std::fprintf(stdout, "  - %s\n", u.c_str());
                }
            }
        }
        std::fflush(stdout);
        return 0;
    }

    auto parsed = JsonDoc::parse(res.body);
    if (res.status != 200 || !parsed.isObject()) {
        std::string err = parsed.isObject() ? parsed.root().str("error") : "";
        return fail(err.empty() ? "Could not update Direct Network settings." : err);
    }
    bool enabled = parsed.root().boolean("enabled", false);
    int port = parsed.root().i32("port", int(DirectConfig::kDefaultPort));
    std::fprintf(stdout, "Direct:   %s (port %d)\n", enabled ? "enabled" : "disabled", port);
    if (enabled && parsed["urls"].isArray() && parsed["urls"].size() > 0) {
        std::fputs("URLs:\n", stdout);
        parsed["urls"].forEachArray([](JsonVal u) {
            if (u.isString()) std::fprintf(stdout, "  - %s\n", u.str().c_str());
        });
    }
    std::fflush(stdout);
    return 0;
}

int runDisplay(const std::vector<std::string>& args) {
    if (args.size() < 3) {
        return fail("Usage: tailscaleconnect display <add|remove> [--width W] [--height H] [--hidpi]");
    }
    const auto& action = args[2];
    if (action == "remove") {
        auto res = localApi(L"DELETE", L"/api/displays/virtual", {}, 15000);
        if (res.status == 0) {
            return fail("TailscaleConnect is not running. Run `tailscaleconnect start` first.");
        }
        auto parsed = JsonDoc::parse(res.body);
        if (res.status != 200) {
            std::string err = parsed.isObject() ? parsed.root().str("error") : "";
            return fail(err.empty() ? "Could not remove virtual display." : err);
        }
        std::fputs("Display:  removed\n", stdout);
        std::fflush(stdout);
        return 0;
    }
    if (action != "add") {
        return fail("Unknown display action `" + action + "`. Expected `add` or `remove`.");
    }

    int width = 1920, height = 1080;
    bool hiDPI = false;
    for (size_t i = 3; i < args.size(); ++i) {
        if (args[i] == "--hidpi") { hiDPI = true; continue; }
        if ((args[i] == "--width" || args[i] == "--height") && i + 1 < args.size()) {
            const bool isW = (args[i] == "--width");
            int val = parseIntStrict(args[++i]).value_or(0);
            if (val < 640 || val > 32768) {
                return fail("Invalid display dimension. Expected an integer between 640 and 32768.");
            }
            if (isW) width = val; else height = val;
        } else {
            return fail("Unknown option `" + args[i] + "`.");
        }
    }

    auto payloadDoc = MutJsonDoc::object();
    payloadDoc.root().set("width", width).set("height", height).set("hiDPI", hiDPI);
    auto res = localApi(L"POST", L"/api/displays", payloadDoc.dump(), 15000);
    if (res.status == 0) {
        return fail("TailscaleConnect is not running. Run `tailscaleconnect start` first.");
    }
    auto parsed = JsonDoc::parse(res.body);
    if (res.status != 200 || !parsed.isObject()) {
        std::string err = parsed.isObject() ? parsed.root().str("error") : "";
        return fail(err.empty() ? "Could not create virtual display." : err);
    }
    std::fprintf(stdout, "Display:  %dx%d (%dx%d px)\n",
                 parsed.root().i32("width", width), parsed.root().i32("height", height),
                 parsed.root().i32("pixelWidth", width), parsed.root().i32("pixelHeight", height));
    std::fflush(stdout);
    return 0;
}

int runWake(const std::vector<std::string>& args) {
    std::string target;
    std::string broadcastOverride;
    for (size_t i = 2; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == "--broadcast") {
            if (i + 1 >= args.size()) return fail("Missing IPv4 address after --broadcast.");
            broadcastOverride = args[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::fputs("Usage: tailscaleconnect wake <peer|mac> [--broadcast <ip>]\n", stdout);
            std::fflush(stdout);
            return 0;
        } else if (!arg.empty() && arg[0] == '-') {
            return fail("Unknown flag: " + arg);
        } else if (target.empty()) {
            target = arg;
        } else {
            return fail("Unexpected argument: " + arg);
        }
    }
    if (target.empty()) {
        return fail("Usage: tailscaleconnect wake <peer|mac> [--broadcast <ip>]");
    }
    if (!broadcastOverride.empty() && !wol::isValidBroadcastIPv4(broadcastOverride)) {
        return fail("Invalid broadcast IPv4 address: " + broadcastOverride);
    }

    auto cached = wol::findCachedPeer(target);
    auto targetInterfaces = wol::resolveInterfaces(target, cached ? &*cached : nullptr);
    auto rawMac = wol::normalizeMac(target);
    if (targetInterfaces.empty()) {
        if (rawMac) {
            std::string err;
            if (!wol::sendMagicPacket(*rawMac, broadcastOverride, &err)) {
                return fail(err.empty() ? "Could not send Wake-on-LAN packet." : err);
            }
            std::fprintf(stdout, "Wake packet sent via %s (%s).\n", deviceName().c_str(), rawMac->c_str());
            std::fflush(stdout);
            return 0;
        }
        return fail("No cached MAC address found for '" + target +
                    "'. Run `tailscaleconnect status` while the peer is online first, or pass a MAC address (XX:XX:XX:XX:XX:XX).");
    }

    std::vector<TailnetPeer> onlinePeers;
    const auto localLans = wol::activeLanInterfaces();
    bool hasLocalMatch = false;
    for (const auto& iface : targetInterfaces) {
        if (wol::matchesSubnet(localLans, iface.subnet, iface.ip)) {
            hasLocalMatch = true;
            break;
        }
    }
    if (!hasLocalMatch) {
        auto ts = readTailnet();
        if (ts.ok()) {
            onlinePeers = availableDesktops(ts.net.peers);
        }
    }

    auto wr = wol::wakeInterfaces(targetInterfaces, broadcastOverride, onlinePeers, deviceName());
    if (!wr.ok) {
        return fail(wr.error.empty() ? "Could not send Wake-on-LAN packet." : wr.error);
    }
    std::fprintf(stdout, "Wake packet sent via %s (%s).\n", wr.via.c_str(), wr.mac.c_str());
    std::fflush(stdout);
    return 0;
}

} // namespace

namespace cli {
int fail(const std::string& msg) {
    std::fprintf(stderr, "Error: %s\n", msg.c_str());
    std::fflush(stderr);
    return 1;
}

std::optional<JsonDoc> fetchStatus() {
    auto res = localApi(L"GET", L"/api/status");
    if (res.status != 200) return std::nullopt;
    auto parsed = JsonDoc::parse(res.body);
    if (!parsed.isObject()) return std::nullopt;
    return parsed;
}
} // namespace cli

std::vector<std::string> commandLineArgs() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> out;
    if (argv) {
        out.reserve(argc);
        for (int i = 0; i < argc; ++i) out.push_back(utf8(argv[i]));
        LocalFree(argv);
    }
    return out;
}

bool isCliCommand(const std::vector<std::string>& args) {
    if (args.size() < 2) return false;
    const std::string cmd = tsc_commande(args[1].c_str());
    return cmd == "start" || cmd == "stop" || cmd == "url" || cmd == "status" ||
           cmd == "garde" || cmd == "accepter" || cmd == "refuser" || cmd == "couper" ||   // TailscaleConnect
           cmd == "liste" || cmd == "historique" || cmd == "autoriser" || cmd == "retirer" || cmd == "toujours" || cmd == "demander" ||
           cmd == "update" || cmd == "direct" || cmd == "display" || cmd == "wake" ||
           cmd == "help" || cmd == "--help" || cmd == "-h";
}

int runCli(const std::vector<std::string>& args, bool attachConsole) {
    if (attachConsole) attachParentConsoleIfNeeded();
    SetConsoleOutputCP(CP_UTF8);
    if (args.size() < 2) {
        printHelp();
        return 0;
    }
    const std::string cmd = tsc_commande(args[1].c_str());
    if (cmd == "help" || cmd == "--help" || cmd == "-h") {
        printHelp();
        return 0;
    }
    if (cmd == "start") return cli::runStart();
    if (cmd == "stop") return cli::runStop();
    if (cmd == "url") return runUrl();
    if (cmd == "status") return cli::runStatus();
    if (cmd == "update") return runUpdate();
    if (cmd == "garde" || cmd == "accepter" || cmd == "refuser" || cmd == "couper" || cmd == "liste" || cmd == "historique" ||
        cmd == "autoriser" || cmd == "retirer" || cmd == "toujours" || cmd == "demander") return runGarde(args);
    if (cmd == "direct") return runDirect(args);
    if (cmd == "display") return runDisplay(args);
    if (cmd == "wake") return runWake(args);
    printHelp();
    return 2;
}
} // namespace tv
