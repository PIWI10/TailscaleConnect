<!-- vitrine:debut -->
<p align="center">
  <img src="docs/vitrine/logo.png" width="200" alt="TailscaleConnect logo">
</p>

<h1 align="center">TailscaleConnect: remote desktop over Tailscale, with your say-so</h1>

<p align="center"><b>Your Omarchy desktop from your phone, over Tailscale, and nothing gets in without your approval.</b></p>

<p align="center">
  A hardened fork of <a href="https://github.com/LewisOrton/tailremote">TailRemote</a>: device allow-list pinned to Tailscale IDs, Accept / Refuse on the PC, view-only devices, red border and one-key cut-off.<br>
  Driven from a glass Tailscale widget in the Omarchy bar. Any browser is the viewer, nothing to install on the phone.
</p>

<p align="center">
  <img src="docs/vitrine/badge-1.png" height="24" alt="C11: WebRTC + NVENC">
  <img src="docs/vitrine/badge-2.png" height="24" alt="QML: Quickshell widget">
  <img src="docs/vitrine/badge-3.png" height="24" alt="Tailscale: tailnet only">
  <img src="docs/vitrine/badge-4.png" height="24" alt="licence: AGPL-3.0">
</p>

<p align="center">
  <a href="#why">Why</a> ·
  <a href="#the-bar-widget">The bar widget</a> ·
  <a href="#install">Install</a> ·
  <a href="#usage">Usage</a> ·
  <a href="#how-it-stays-close-to-tailremote">How it stays close to TailRemote</a> ·
  <a href="#known-limits">Known limits</a>
</p>

<p align="center">
  <a href="#install"><img src="docs/vitrine/bouton-1.png" height="36" alt="Install"></a>
  <a href="#why"><img src="docs/vitrine/bouton-2.png" height="36" alt="Why this fork"></a>
</p>

<p align="center">
  <img src="docs/vitrine/hero.png" width="100%" alt="The glass widget, idle and during a session (demo data in every screenshot).">
</p>
<p align="center"><sub>The glass widget, idle and during a session (demo data in every screenshot).</sub></p>
<!-- vitrine:fin -->

> 🇫🇷 [Lire en français](README.fr.md)

## Demo

![TailscaleConnect demo: the bar widget on the PC and the phone's browser side by side](docs/tailscaleconnect/demo.webp)

The phone (Chrome on an Android emulator, over the tailnet) opens the PC's page; the PC asks for approval; once
accepted the desktop streams to the phone and the bar turns red; **Cut everything** ends it. Demo data only.
[Full-quality MP4](https://github.com/PIWI10/TailscaleConnect/releases/download/v0.1.0/tailscaleconnect-demo.mp4).

## Why

TailscaleConnect is a hardened fork of [TailRemote](https://github.com/LewisOrton/tailremote) by Lewis Orton
(AGPL-3.0). It keeps TailRemote's engine, which is excellent: a pure-C WebRTC stack, hardware HEVC/H.264, a 500 KB
host, and any browser as the viewer. It adds what TailRemote lacks once your tailnet also holds a NAS, servers or
other people's machines.

In Tailscale mode, TailRemote asks for **no authentication at all**: any machine on the tailnet that reaches port 7443
takes over the desktop. When every device sits on the same account (PC, phone, NAS, VPS), one compromised machine is
enough to compromise the PC. TailscaleConnect closes that door, and puts the whole thing in the Omarchy bar.

| | TailRemote 2.3 | TailscaleConnect |
|---|---|---|
| Who can connect | any device on the tailnet | **allow-list of devices**, checked with `tailscale whois` and **pinned to their stable ID** on first contact |
| On every new connection | nothing | **Accept / Refuse prompt on the PC** (approval lasts 4 h by default) |
| Rights | full control | **control** or **view only** per device (no keyboard, mouse, clipboard or files) |
| During a session | nothing visible | **red window border**, notification on open and close, red bar pill |
| Emergency stop | quit the app | **`tailscaleconnect couper`** or **Super+Ctrl+Alt+Esc**: everything closed, approvals revoked |
| Audit trail | none | **journal** in `~/.local/state/tailscaleconnect/journal.jsonl` |
| LAN mode (plain HTTP) | can be switched on from the panel | **refused** until `reseau_local` is set to `true` |
| Calls to tailremote.com | update check + translations | **none** (translations served by the host, update check off) |
| Phone keyboard | ignored by the Linux host (only special keys) | **typed as-is** (accents, €, emoji), whatever the PC's layout |
| Phone screen during a session | goes to sleep | **stays on** (Screen Wake Lock) until the session ends |
| Frame rate on a 300 Hz screen | up to ~82 fps sent for 60 requested | **paced on capture start** (58–62 fps measured) |
| Start | service enabled at login | **on demand** (service installed, not enabled) |

## The bar widget

TailscaleConnect replaces Omarchy's Tailscale widget with a glass one: the tailnet, the remote desktop and your
machines in a single popup.

The popups are shown in the header above. In the bar, during a session:

<p><img src="docs/tailscaleconnect/pastille-session.png" height="44" alt="Bar pill during a session"></p>

- **Bar pill**: green outline when the tailnet is up; red outline, pulsing dot and **Session** during a session;
  red dot while an access request waits. Left click: popup. Right click: Tailscale off / on. Middle click: refresh.
- **Tailscale card**: PC name, state and address, switch.
- **Remote desktop card**: stopped, ready or in session, with a switch to start or stop the service. Each access
  request shows up in an amber card with **Refuse** and **Accept**. Connected devices and a big **Cut everything**
  button appear during a session.
- **Machines**: online first; click to copy the address, buttons to send a file (Taildrop) or copy.
- **⚙ button**: Omarchy's original Tailscale panel, kept as is for exit nodes, Mullvad and accounts.

The widget texts are in French, like the command-line tool.

## Install

**From a release** (Arch x86_64 or aarch64, checked with `SHA256SUMS.txt`):

```bash
sudo pacman -U tailscaleconnect-*-x86_64.pkg.tar.zst   # from https://github.com/PIWI10/TailscaleConnect/releases
tailscaleconnect-widget                                  # widget in the bar + cut-off shortcut, for your user
omarchy restart shell
```

**From source** — requirements: Omarchy (Hyprland), `cmake`, `ninja`, `wayland-protocols`, PipeWire, Tailscale, `jq`.

```bash
git clone https://github.com/PIWI10/TailscaleConnect
cd TailscaleConnect
linux/packaging/tailscaleconnect/installer.sh
omarchy restart shell
```

The script builds, runs the tests, then installs into `~/.local/opt/tailscaleconnect` (binary + web page), creates the
`~/.local/bin/tailscaleconnect` command and the `tailscaleconnect.service` user unit **without enabling it**. It copies
the widget to `~/.config/omarchy/plugins/piwi.tailscaleconnect` and swaps it in for the Tailscale widget in the bar
(backup of `shell.json` first), and adds the **Super+Ctrl+Alt+Esc** cut-off binding to
`~/.config/hypr/bindings.lua` if it is not there yet (backup first). Nothing runs as root.

Once, on the Tailscale side: turn on **HTTPS Certificates** in the
[admin console](https://login.tailscale.com/admin/dns), so that `tailscale serve` can publish
`https://<pc>.<tailnet>.ts.net:7443`. Machine names that request a certificate then appear in public Certificate
Transparency logs.

## Usage

```bash
tailscaleconnect up                       # start (or: systemctl --user start tailscaleconnect, or the widget switch)
tailscaleconnect garde                    # allowed devices, pending requests, sessions
tailscaleconnect accepter <device>        # accept a pending request without the notification
tailscaleconnect refuser <device>         # refuse it (no new request for 2 min)
tailscaleconnect couper                   # close everything now (also Super+Ctrl+Alt+Esc)
systemctl --user stop tailscaleconnect    # stop
```

From the phone (or another machine on the tailnet), open `https://<pc>.<tailnet>.ts.net:7443`. The page waits for
the PC's answer: an "access request" notification offers **Accept** or **Refuse** (50 s to answer), and the widget
shows the same request.

### Settings: `~/.config/tailscaleconnect/garde.json`

Created on first start **with no allowed device**, and re-read live.

```json
{
  "appareils": {
    "my-phone": { "controle": true },
    "living-room-tablet": { "controle": false }
  },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false,
  "verifier_maj": false
}
```

- `appareils`: Tailscale device name (first label of the MagicDNS name, as in `tailscale status`).
  `controle: false` = view only. Optional `"id": "n…CNTRL"` enforces its Tailscale StableID. Without it, the StableID
  seen on first contact is recorded in `~/.local/state/tailscaleconnect/empreintes.json`, and another machine taking
  that name later is refused (a node can rename itself, not change its ID).
- `accord_sur_le_pc`: ask on the PC for every new connection (otherwise the allow-list is enough).
- `duree_accord_min`: how long an approval lasts (1 min to 7 days).
- `reseau_local`: allow TailRemote's LAN mode (plain HTTP + token); devices there are named `lan-192-168-1-20`.
- `verifier_maj`: query `updates.tailremote.com` (re-read every minute).

### Journal: `~/.local/state/tailscaleconnect/journal.jsonl`

One JSON line per event: `demarrage`, `refuse_inconnu`, `empreinte_enregistree`, `empreinte_differente`,
`accord_demande`, `accorde`, `refuse`, `sans_reponse`, `accord_expire`, `session_ouverte`, `session_fermee`, `coupure`,
`arret`.

```json
{"quand":"2026-12-21T18:25:16+0100","evenement":"accorde","appareil":"my-phone","ip":"100.64.0.9","detail":"notification"}
```

## How it stays close to TailRemote

Everything TailscaleConnect adds lives in its own files, hooked into TailRemote at a handful of points, so upstream
changes can be merged every week with `scripts/tailscaleconnect-amont.sh` (merge, hook check, build, tests, bench).

| Files | Role |
|---|---|
| `linux/src/host/tsconnect_garde.c/.h` | the guard: settings, `tailscale whois`, approvals, view-only, session watch, red border, journal, local `/api/tailscaleconnect/*` routes, sub-commands |
| `linux/src/host/tsconnect_texte*.c` | phone keyboard text, typed by a second Wayland virtual keyboard with a generated XKB keymap |
| `linux/src/host/tsconnect_bordure.c` | Hyprland border colour conversion (tested alone, hex only) |
| `web/tsconnect-eveil.js` | keeps the phone screen on during a session |
| `omarchy/piwi.tailscaleconnect/` | the glass bar widget (Omarchy's Tailscale widget, MIT, plus `GlassPopup.qml` and friends) |
| `linux/tests/tailscaleconnect/` | end-to-end guard bench (28 checks) and performance bench |
| `linux/packaging/tailscaleconnect/installer.sh` | per-user install, service not enabled, widget swap |

Hooks in TailRemote's code: `tr_host_http.c` (LAN mode refused up front, guard before API routing),
`tr_host_media.c` (view-only, text input), `tr_host.c` (guard start/stop, update check behind `verifier_maj`),
`main.c` (sub-commands, web folder next to the binary), `tr_capture_hypr.c` (frame pacing), `tr_encoder.c`
(`TSCONNECT_ENCODEUR=nvenc|vaapi`), `tr_tailscale_proxy_peer.c` (test build only), `web/i18n.js`, `web/index.html`,
`linux/CMakeLists.txt`.

What TailRemote already checked is kept: Tailscale Funnel requests refused, relay accepted only when owned by root
(`tailscaled`), local key for requests from the PC itself, `Origin` header check, WebRTC candidates limited to tailnet
addresses.

## Measurements

ROG Strix G16, 2560×1600 screen at 300 Hz driven by the RTX 5080 (NVENC), headless Chromium as viewer:

| Case | Frames/s | Host CPU | Hyprland CPU |
|---|---|---|---|
| TailRemote, still screen | up to ~82 (60 requested) | 14 % of a core | ~35 % |
| TailscaleConnect, still screen | 58–62 | 12–17 % | ~35 % |
| Intel VA-API instead of NVENC | 66 | 63 % | ~38 % |

The Intel encoder is ruled out on a PC whose screen is driven by the NVIDIA card: shared buffers allocated on the
Intel chip are refused and capture falls back to CPU copies. True zero-copy (buffers allocated on the NVIDIA card and
handed to NVENC through EGL/CUDA) would save 20 to 35 % of a core; not done yet.

## Tests

```bash
cmake -S linux -B linux/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build linux/build
ctest --test-dir linux/build                     # 19 tests (17 from TailRemote + border + text)
linux/tests/tailscaleconnect/banc_garde.sh       # 28 checks of the guard, no browser, nothing on screen
linux/tests/tailscaleconnect/compare_encodeurs.sh nvenc 15   # performance bench
```

Also checked for real: a session from an Android phone over the actual tailnet (approval from the notification,
HEVC 2560×1600 at 60 fps, sound), a NAS on the same tailnet identified and refused, cut-off in the middle of a session,
view-only (the real cursor never moves), red border set and restored exactly. Phone keyboard text was checked on the PC
(typed into a terminal), not yet from a phone.

## Known limits

TailscaleConnect runs on Omarchy (Hyprland) and on other wlroots compositors such as sway (checked under headless sway:
display list, 30 fps stream, keyboard text, the 28-check guard bench). Outside Hyprland there is no red window border
(notifications only) and no virtual displays. GNOME, KDE, Windows and macOS hosts are planned in [`ROADMAP.md`](ROADMAP.md).

- When answering with `tailscaleconnect accepter`, the notification stays until it times out.
- If TailscaleConnect is killed (SIGKILL) during a session, the border stays red: `hyprctl reload` restores it.
- Approvals are tracked per IP address: the same device over IPv4 and IPv6 asks twice.
- With `reseau_local: true`, a visitor holding the token gets the page with the host state before approval (APIs stay
  blocked until approval).
- The widget is a frozen copy of Omarchy's Tailscale widget; see [its README](omarchy/piwi.tailscaleconnect/README.md)
  to carry Omarchy updates over.

<!-- vitrine:avis:debut -->
## Disclaimer

Independent personal project, not affiliated with Tailscale Inc. or with TailRemote's author. Tailscale is a trademark of its owner. A remote desktop gives full control of your computer: keep the allow-list short and the approval prompt on.
<!-- vitrine:avis:fin -->

## License

AGPL-3.0, like TailRemote (see [`LICENSE`](LICENSE) and [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md)).
This is a modified version of TailRemote © Lewis Orton; TailRemote's original README is in
[`docs/tailscaleconnect/README.tailremote.md`](docs/tailscaleconnect/README.tailremote.md).
The bar widget starts from Omarchy's Tailscale widget (MIT, see
[`omarchy/piwi.tailscaleconnect/README.omarchy.md`](omarchy/piwi.tailscaleconnect/README.omarchy.md)).

<!-- vitrine:famille:debut -->
---

<p align="center"><sub>
  <b>Omarchy Glass</b>, from the same family:<br>
  <a href="https://github.com/PIWI10/omarchy-ezfarming-glass">EZfarming Glass</a>
</sub></p>
<!-- vitrine:famille:fin -->
