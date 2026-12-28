#!/usr/bin/env bash
# TailscaleConnect — reprendre les nouveautés de TailRemote (dépôt « upstream »).
#
#   scripts/tailscaleconnect-amont.sh
#
# Fusionne upstream/main dans la branche courante (le README de TailscaleConnect est gardé grâce à
# .gitattributes « README.md merge=ours »), recompile, relance les tests de TailRemote et le
# banc d'essai de la garde. S'arrête au premier conflit ou au premier test raté : rien n'est
# poussé, à vérifier puis `gh-projet ~/Projects/tailscaleconnect -m "…"`.
set -euo pipefail

RACINE=$(cd "$(dirname "$0")/.." && pwd)
cd "$RACINE"

git remote get-url upstream >/dev/null 2>&1 || git remote add upstream https://github.com/LewisOrton/tailremote
git config merge.ours.driver true
if ! git diff --quiet || ! git diff --cached --quiet; then
    echo "Des modifications ne sont pas commitées : commitez-les d'abord." >&2
    exit 1
fi

git fetch -q upstream
avant=$(git rev-parse --short HEAD)
nouveaux=$(git rev-list --count HEAD..upstream/main)
echo "$nouveaux commit(s) de TailRemote à reprendre."
[ "$nouveaux" -gt 0 ] || exit 0

if ! git merge --no-edit -m "Reprise de TailRemote $(git rev-parse --short upstream/main)" upstream/main; then
    echo "Conflit : à résoudre à la main (les points d'accroche de TailscaleConnect sont listés dans le README)." >&2
    exit 2
fi

grep -q "tsconnect_garde_requete" linux/src/host/tr_host_http.c || { echo "Point d'accroche perdu : tr_host_http.c" >&2; exit 3; }
grep -q "tsconnect_garde_lecture_seule" linux/src/host/tr_host_media.c || { echo "Point d'accroche perdu : tr_host_media.c" >&2; exit 3; }
grep -q "tsconnect_garde_demarrer" linux/src/host/tr_host.c || { echo "Point d'accroche perdu : tr_host.c" >&2; exit 3; }
grep -q "tsc_langue_choisir" linux/src/main.c || { echo "Point d'accroche perdu : main.c (langue)" >&2; exit 3; }
grep -q "tsconnect_cli" linux/src/main.c || { echo "Point d'accroche perdu : main.c" >&2; exit 3; }
grep -q "tsconnect_appareils_cli" linux/src/main.c || { echo "Point d'accroche perdu : main.c (appareils)" >&2; exit 3; }
grep -q "tsconnect_lien_cli" linux/src/main.c || { echo "Point d'accroche perdu : main.c (lien)" >&2; exit 3; }
[ "$(grep -c "tsconnect_tls_appelant" linux/src/host/tr_host_http.c)" -ge 3 ] || { echo "Point d'accroche perdu : tr_host_http.c (relais HTTPS)" >&2; exit 3; }
grep -q "tr_tailscale_serve_st" linux/src/host/tr_host.c && { echo "tr_host.c appelle tailscale serve sans passer par tsconnect_publier" >&2; exit 3; }
grep -q "tsconnect_gpu_voulu" linux/src/capture/tr_capture_wayland_dmabuf.c || { echo "Point d'accroche perdu : tr_capture_wayland_dmabuf.c (carte NVIDIA)" >&2; exit 3; }
grep -q "tsconnect_gpu_copier" linux/src/encoder/tr_encoder_nvenc.c || { echo "Point d'accroche perdu : tr_encoder_nvenc.c (carte NVIDIA)" >&2; exit 3; }
grep -q "tsconnect_depart_us" linux/src/capture/tr_capture_hypr.c || { echo "Point d'accroche perdu : tr_capture_hypr.c (cadence)" >&2; exit 3; }
grep -q "TSCONNECT_ENCODEUR" linux/src/encoder/tr_encoder.c || { echo "Point d'accroche perdu : tr_encoder.c" >&2; exit 3; }
grep -q "tsconnect_saisie(" linux/src/host/tr_host_media.c && grep -q "tsconnect_raccourci(" linux/src/host/tr_host_media.c || { echo "Point d'accroche perdu : saisie de texte" >&2; exit 3; }
grep -q "installerClavier" web/input-touch.js || { echo "Point d'accroche perdu : web/input-touch.js (clavier tactile)" >&2; exit 3; }
grep -q "TSCONNECT_TEXTE_MARQUE" linux/src/tr_input_keyboard.c || { echo "Point d'accroche perdu : tr_input_keyboard.c (table de texte prise pour la disposition)" >&2; exit 3; }
grep -q "installerEveil(" web/app.js || { echo "Point d'accroche perdu : web/app.js (veille)" >&2; exit 3; }
grep -q "DEFAULT_CDN_BASE = '/i18n'" web/i18n.js || { echo "Traductions de nouveau chargées depuis l'extérieur : web/i18n.js" >&2; exit 3; }
if grep -rnE "https?://[a-z0-9.-]*tailremote\.com" web/*.js | grep -v "SKILL.md" | grep -q .; then
    echo "Nouvel appel vers tailremote.com dans la page :" >&2
    grep -rnE "https?://[a-z0-9.-]*tailremote\.com" web/*.js | grep -v "SKILL.md" >&2
    exit 3
fi

python3 -I scripts/tailscaleconnect-langue.py >&2      # un texte français sans son anglais ?
python3 -I scripts/tailscaleconnect-nom.py      # TailRemote -> TailscaleConnect dans les nouveautés Windows et macOS
# Windows et macOS : mêmes portes, vérifiées ici par leur présence et dans la CI par leurs tests (test_garde.py, GardeTests).
accroche() {  # fichier, nombre minimal, motif
    [ "$(grep -cE "$3" "$1")" -ge "$2" ] || { echo "Point d'accroche perdu : $1 ($3)" >&2; exit 3; }
}
accroche linux/src/capture/tr_portal_session.c 2 'renoncements\) != depart'
accroche linux/src/capture/tr_portal_session.c 1 'tr_portal_eis_open\(ps\)'
accroche linux/src/capture/tr_portal_eis.c 1 'caractere_absent\(ps, device, cp\)'
accroche linux/src/capture/tr_capture_hypr.c 1 'tsconnect_x11_session\(\)'
accroche linux/src/tr_input_wayland.c 1 'tsconnect_x11_ops'
accroche windows/host/rtc/Input.cpp 1 'viderFile\(\); \}'
accroche linux/src/host/tr_host_http.c 1 '^    tsconnect_tls_requete\('
accroche linux/src/host/tr_host_offer.c 1 'client_id\[0\] && !tsconnect_garde_lecture_seule'
accroche linux/src/host/tr_host_transfer.c 1 'tsconnect_garde_appelant_coupe\(\)'
accroche linux/src/host/tr_host_sessions.c 1 'tsconnect_garde_lecture_seule\(owner\)'
accroche windows/host/Main.cpp 1 'choisirLangue\(\)'
accroche macos/Sources/TailRemote/App.swift 1 'TsLangue\.choisir\('
accroche windows/host/HostAuth.cpp 2 'set_post_body_handler'
accroche windows/host/HostAuth.cpp 2 'set_stream_guard'
accroche windows/host/HostSessionRoutes.cpp 1 'clientId.empty\(\) && !state.garde.regarderSeulement'
accroche windows/host/TailHTTP.cpp 1 'apresCorps\(req, res\)'
accroche macos/Sources/TailRemote/Server.swift 1 'interdit\(\) \{ throw'
accroche macos/Sources/TailRemote/Media/MediaEngine.swift 1 'clientID.isEmpty, !regarderSeulement'
accroche windows/host/HostAuth.cpp 4 'gardeRefuse\('
accroche windows/host/HostAuth.cpp 1 'garde\.reseauLocal\(\)'
accroche windows/host/Host.cpp 2 'garde\.demarrer\('
accroche windows/host/Host.cpp 1 'garde\.tour\('
accroche windows/host/Host.cpp 1 'garde\.aFermer\('
accroche macos/Sources/TailRemote/HostController.swift 1 'garde\.aFermer\('
accroche linux/src/host/tsconnect_saisie.c 1 'tsconnect_fenetre_chromium\(\)'
accroche windows/host/Host.cpp 1 'garde\.regarderSeulement\('
accroche windows/host/HostSessionRoutes.cpp 1 'interdireSaisie\('
accroche windows/host/HostRoutes.cpp 1 'state\.local\(r\) && vdd::isProcessElevated'
accroche windows/host/VirtualDisplayPackage.cpp 1 'if constexpr \(updater::kMisesAJourDeTailRemote\)'
accroche windows/installer/Installer.cpp 1 'gOptRemoteUnlock = false'
accroche windows/host/TsGarde.cpp 1 'proprietaireDeConfiance'
accroche windows/host/updater/Updater.h 1 'kMisesAJourDeTailRemote = false'
grep -q '^ *ensureDefaultLaunchAtLogin' windows/host/Main.cpp && { echo "Windows : lancement au démarrage de nouveau activé d'office" >&2; exit 3; }
accroche macos/Sources/TailRemote/Server.swift 2 'gardeRefuse\('
accroche macos/Sources/TailRemote/ServerDirectAuth.swift 2 'gardeRefuse\('
accroche macos/Sources/TailRemote/ServerDirectAuth.swift 1 'guard garde\.reseauLocal'
accroche macos/Sources/TailRemote/Media/MediaEngine.swift 1 'broadcastPressePapiers'
accroche macos/Sources/TailRemote/Media/MediaEngine.swift 1 'saisieInterdite'
accroche macos/Sources/TailRemote/Server.swift 1 'listener\.run\(auPret'
accroche macos/Sources/TailRemote/App.swift 1 'ExemplaireUnique\.prendre'
accroche web/session.js 1 'onDisplayGone\?\.\(error\)'
accroche macos/Sources/TailRemote/Updater.swift 1 'misesAJourDeTailRemote: Bool = false'
# Ce que TailRemote 2.4 fait d'office et que ce projet ne fait pas (tsc_politique.h, Politique.swift).
accroche linux/src/host/tr_host.c 1 '!TSC_ANNONCER_SUR_LE_RESEAU'
accroche linux/src/host/tr_host.c 1 'TSC_RESEAU_LOCAL_D_OFFICE'
accroche linux/src/host/tr_host_http.c 1 '!TSC_MISES_A_JOUR_DE_TAILREMOTE'
accroche windows/host/Host.cpp 1 '!TSC_ANNONCER_SUR_LE_RESEAU'
accroche windows/host/DirectNetwork.cpp 1 'TSC_RESEAU_LOCAL_D_OFFICE'
accroche macos/Sources/TailRemote/DirectNetworkBonjour.swift 1 'guard Politique\.annoncerSurLeReseau'
accroche macos/Sources/TailRemote/DirectNetwork.swift 1 'Politique\.reseauLocalDOffice'
# « Regarder seulement » : tout message de saisie passe par ces contrôles, quel que soit son numéro.
accroche linux/src/host/tr_host_media.c 1 '^    if \(tsconnect_garde_lecture_seule\(s->owner\)\) in = NULL;'
accroche windows/host/rtc/Session.cpp 2 'saisieInterdite_\(\)'
accroche windows/host/Main.cpp 2 'garde\.(ajouter|choisir)'
accroche windows/host/Host.cpp 3 'api/tailscaleconnect/(liste|historique|appareil)'
accroche macos/Sources/TailRemote/App.swift 1 'gardeMenu\.ajouter'
accroche macos/Sources/TailRemote/HostController.swift 3 'api/tailscaleconnect/(liste|historique|appareil)'
[ "$(grep -c 'controls.handle(data)' macos/Sources/TailRemote/Media/MediaEngine.swift)" = 1 ] || { echo "macOS : une saisie passe sans contrôle (MediaEngine.swift)" >&2; exit 3; }
grep -q 'shutil.rmtree(i18n_dir)' scripts/minify-web.py && { echo "Les traductions seraient retirées des paquets : scripts/minify-web.py" >&2; exit 3; }

cmake -S linux -B linux/build -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build linux/build
ctest --test-dir linux/build --output-on-failure
linux/tests/tailscaleconnect/banc_garde.sh

echo "Reprise réussie ($avant → $(git rev-parse --short HEAD)). Réinstaller : linux/packaging/tailscaleconnect/installer.sh"
