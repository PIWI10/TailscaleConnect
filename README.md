<!-- vitrine:debut -->
<p align="center"><img src="docs/vitrine/banniere.png" width="100%" alt="TailscaleConnect: your PC in your phone's browser, with your say-so. A phone drawing a smiling heart in Paint on the PC, next to the Omarchy widget during a session."></p>

<h3 align="center">Remote desktop over Tailscale for Windows, Mac and Linux.<br>Nothing to install on the phone. Nobody gets in until you say so.</h3>

<p align="center">
  <a href="https://github.com/PIWI10/TailscaleConnect/releases/latest"><b>⬇ Download</b></a> ·
  <a href="https://github.com/PIWI10/TailscaleConnect/releases/download/v0.7.0/tailscaleconnect-0.7.0.mp4"><b>▶ Watch with sound (40 s)</b></a> ·
  <a href="#get-started">Get started</a> ·
  <a href="#why">Why this fork</a> ·
  <a href="#how-it-compares">Compare</a> ·
  <a href="README.fr.md">🇫🇷 Français</a>
</p>
<!-- vitrine:fin -->

<p align="center"><a href="https://github.com/PIWI10/TailscaleConnect/releases/download/v0.7.0/tailscaleconnect-0.7.0.mp4"><img src="docs/tailscaleconnect/demo.webp" width="100%" alt="The film: drawing on a PC from a phone, access requests, rights for each device, cutting everything with one shortcut"></a></p>
<p align="center"><sub>Real session: a phone-sized browser drives a Windows 11 PC. Waiting times are cut; device names are examples.</sub></p>

| | |
|:---:|:---:|
| <img src="docs/vitrine/film-1.jpg" alt="Typing in Notepad on the PC from the phone"><br>**Your PC, live**<br>See it, touch it, type on it, emoji included. Any recent browser will do | <img src="docs/vitrine/film-2.jpg" alt="Access requests on Omarchy, Windows and Mac"><br>**You open the door**<br>A new device asks first, on the PC. No answer means no |
| <img src="docs/vitrine/film-3.jpg" alt="Rights of each device in the Omarchy widget and the Windows menu"><br>**Rights for each device**<br>Control, watch only, for 15 minutes, or always accepted | <img src="docs/vitrine/film-4.jpg" alt="Super Ctrl Alt Escape cuts every session"><br>**One move, everyone is out**<br>`Super+Ctrl+Alt+Esc` on Omarchy, one click everywhere else |

- **Stays on your tailnet**: no account to create, no cloud in the middle, no call to anyone's update server
- **Pinned identities**: a stranger who takes your phone's name is refused, its Tailscale ID is not the same
- **You always see it**: red banner or border while somebody is connected, and a history of every visit and refusal
- **Small**: 0.4 to 1.3 MB to download, hardware video when your machine has it
- **Free and open source** (AGPL-3.0), built on Lewis Orton's excellent [TailRemote](https://github.com/LewisOrton/tailremote)

## Get started

You need [Tailscale](https://tailscale.com/download) on the PC and on the phone, on the same tailnet, with
[HTTPS certificates](https://login.tailscale.com/admin/dns) turned on once.

| Your computer | Take this from the [latest release](https://github.com/PIWI10/TailscaleConnect/releases/latest) | Then |
|---|---|---|
| **Windows 10/11** | `…-windows-x64-setup-unsigned.exe` | not signed yet: *More info*, then *Run anyway* |
| **Mac** (Apple Silicon) | `…-macos-arm64-unsigned.dmg` | not signed yet: *Privacy & Security > Open Anyway*, then allow Screen Recording and Accessibility |
| **Linux Mint, Ubuntu, Debian** | `tailscaleconnect_…_amd64.deb` | `sudo apt install ./tailscaleconnect_*_amd64.deb` and `sudo tailscale set --operator=$USER` |
| **Omarchy, Arch** | `tailscaleconnect-…-x86_64.pkg.tar.zst` | `sudo pacman -U …`, `tailscaleconnect-widget`, `omarchy restart shell` |

1. Start it, and allow your phone: **Devices** in the widget, the window or the icon's menu.
2. Open `https://<your-pc>.<your-tailnet>.ts.net:7443` on the phone (on Linux, scan the QR code).
3. Accept on the PC. That's it.

English and French: the app follows your system's language, and is in English everywhere else. The film and its stills
show it in French. Windows and macOS are new: see
[what was checked and what was not](docs/tailscaleconnect/WINDOWS-MACOS.md).

## Why

TailscaleConnect is a hardened fork of [TailRemote](https://github.com/LewisOrton/tailremote) by Lewis Orton
(AGPL-3.0). It keeps TailRemote's engine, which is excellent: a pure-C WebRTC stack, hardware HEVC/H.264, a 500 KB
host, and any browser as the viewer. It adds what TailRemote lacks once your tailnet also holds a NAS, servers or
other people's machines.

In Tailscale mode, TailRemote asks for **no authentication at all**: any machine on the tailnet that reaches port 7443
takes over the desktop. When every device sits on the same account (PC, phone, NAS, VPS), one compromised machine is
enough to compromise the PC. TailscaleConnect closes that door, and puts the whole thing in the Omarchy bar.

| | TailRemote 2.4 | TailscaleConnect |
|---|---|---|
| Who can connect | any device on the tailnet | **allow-list of devices**, checked with `tailscale whois` and **pinned to their stable ID** on first contact |
| On every new connection | nothing | **Accept / Refuse prompt on the PC** (approval lasts 4 h by default), or access for **15 min, 1 h**, or **watch only this time**; a device you trust can be **always accepted** |
| Rights | full control | **control** or **view only** per device (no keyboard, mouse, clipboard or files) |
| During a session | nothing visible | **red window border**, notification on open and close, red bar pill |
| Emergency stop | quit the app | **`tailscaleconnect disconnect`** or **Super+Ctrl+Alt+Esc**: everything closed, approvals revoked |
| Audit trail | none | **journal** in `~/.local/state/tailscaleconnect/journal.jsonl` |
| LAN mode (plain HTTP) | on by itself when Tailscale is missing, and announced on the network | **refused** until `reseau_local` is set to `true`, never announced |
| Calls to tailremote.com | update check + translations; installs its own updates | **none** (translations served by the host, updates off: they would remove the guard) |
| Phone keyboard | sent word by word | **typed live, letter by letter** (accents, €, emoji, autocorrect), with the PC's own layout; Ctrl+A stays Ctrl+A on AZERTY |
| Phone screen during a session | goes to sleep | **stays on** (Screen Wake Lock) until the session ends |
| Frame rate on a 300 Hz screen | up to ~82 fps sent for 60 requested | **paced on capture start** (58–62 fps measured) |
| Start | service enabled at login | **on demand** by default; **Start at login** switch in the widget (off until you turn it on) |
| Without Tailscale Inc. | needs `tailscale serve` and a `ts.net` certificate | also works with a self-hosted **[Headscale](docs/tailscaleconnect/HEADSCALE.md)** and your own certificate |
| Desktops | Hyprland, sway, GNOME, KDE | the same, plus **Linux Mint and other X11 desktops** |
| Capture on an NVIDIA card | through CPU memory | **stays on the card** (3–4 % of a core instead of 10–53 %) |
| Sharing the link | `tailscale serve` URL in the native panel | **link + QR code in the bar widget**, `tailscaleconnect link --qr` in a terminal |

## How it compares

TailRemote's comparison table, with a TailscaleConnect column added. **The TailscaleConnect column is ours and only
states what was checked on this fork; every other column is copied from
[TailRemote's README](https://github.com/LewisOrton/tailremote#how-it-compares) (Lewis Orton) and was not re-checked
here.**

| | **TailscaleConnect** | TailRemote | TeamViewer / AnyDesk | RustDesk | Parsec | Moonlight + Sunshine |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **Browser viewer (no viewer app)** | **Yes (any browser)** | **Yes (any browser)** | Web (account / cloud) | Web (Pro / preview) | No | No |
| **Host package size** | **539 KB** Arch x86_64 `.pkg.tar.zst`, **402 KB** amd64 `.deb` (v0.6.0) | **0.54 MB** macOS / **0.52 MB** Win / **272 KB** Omarchy | ~100-200 MB+ | ~20-40 MB | ~25-70 MB | ~40-100+ MB |
| **No vendor cloud & no paywall** | **Yes** (AGPL-3.0, tailnet only, no call to tailremote.com) | **Yes** (AGPL-3.0, Tailscale / LAN) | No (paid / popups) | Self-host or relay | Account / Warp paid | **Yes** (LAN / VPN) |
| **Hardware HEVC up to 120fps** | **Yes** (TailRemote's engine; 60 fps at 2560×1600 measured here, 120 fps not tested) | **Yes** | No (office FPS) | Partial | **Yes** | **Yes** |
| **Virtual display + Match screen** | Hyprland headless displays (TailRemote's, Hyprland only) | **Yes** (native / 1-click VDD) | Limited / paid | Manual setup | Paid (Warp) | Manual setup |
| **Remote unlock (Lock / UAC)** | Not on Linux; TailRemote's helper works on macOS (checked), not tried on Windows | **Yes** (native helper) | **Yes** | **Yes** | Limited | **Yes** |
| **Agent-ready CLI + `SKILL.md`** | **Yes** (TailRemote's, plus `guard` / `accept` / `refuse` / `disconnect` / `link` / `computers` / `watch` / `devices` / `allow` / `remove` / `history`) | **Yes** | No | No | No | No |
| **Ad-hoc support for non-tech users** | No (the viewer must be on your tailnet and on the allow-list) | No (needs Tailscale or LAN/VPN) | **Yes** | **Yes** | Account | No (LAN / VPN) |
| **Linux host** | **Yes** (Omarchy, Linux Mint, GNOME, KDE, sway) | **Yes** (Omarchy · Arch / Hyprland) | **Yes** | **Yes** | Client only | **Yes** |
| **HDR / 4:4:4 / Gamepad streaming** | No | No (4:2:0 SDR desktop focus) | No | No | **Yes** (4:4:4 paid) | **Yes** |

Who may connect and what the PC shows during a session are compared with TailRemote in the table under [Why](#why).

## The bar widget

TailscaleConnect replaces Omarchy's Tailscale widget with a glass one: the tailnet, the remote desktop and your
machines in a single popup.

The popups are shown further down. In the bar, during a session:

<p><img src="docs/tailscaleconnect/pastille-session.png" height="44" alt="Bar pill during a session"></p>

- **Bar pill**: green outline when the tailnet is up; red outline, pulsing dot and **Session** during a session;
  red dot while an access request waits. Left click: popup. Right click: Tailscale off / on. Middle click: refresh.
- **Tailscale card**: PC name, state and address, switch.
- **Remote desktop card**: stopped, ready or in session, with a switch to start or stop the service. Each access
  request shows up in an amber card with **Refuse**, **Watch** and **Accept**, for 15 min, 1 h, this time, or always. Connected devices and a big **Disconnect everyone**
  button appear during a session.
- **Share row** (when the tailnet is up and no session is running): the connection link
  `https://<pc>.<tailnet>.ts.net:7443`, a **Copy** button and a **QR code** button. Scan the QR code from your phone
  instead of typing the address.
- **Start at login** switch, off by default: enables or disables the user service. The
  approval prompt on the PC stays required either way.
- **Machines**: online first; click to copy the address, buttons to send a file (Taildrop) or copy. A computer of
  your tailnet where TailscaleConnect is running gets a **Connect ↗** button that opens it in the browser, like
  "My Devices" in TailRemote's panel (see below).
- **⚙ button**: Omarchy's original Tailscale panel, kept as is for exit nodes, Mullvad and accounts.

The widget follows the language picked in Omarchy (*Setup > Region > Language*): French, or English for every other one.

### Who can connect, and who did

<p><img src="docs/tailscaleconnect/widget-acces-en.png" width="100%" alt="An access request with its durations, the list of allowed devices, and the history (demo data)"></p>

- **Always accept**: for a device of yours, pick it on the request or in **Devices**, and this PC stops asking for it. Off by
  default, one device at a time, tied to its Tailscale identity and never over the LAN mode. Whoever holds that device, unlocked, gets in.
- **Access request**: with 15 min or 1 h, the session itself ends when the time is up. **Watch** lets the device see the screen
  for this time without touching anything. The notification has the same choices, and closes once you answer anywhere.
- **Devices**: every device of your tailnet. Allow one (control or watch), change its rights or remove it; its
  session ends at once. A new device is tied to its Tailscale ID right away, so another one cannot take its name.
- **History**: the latest sessions with their length, refusals and cut-offs.

The same from a terminal, on any desktop:

```bash
tailscaleconnect devices                       # devices of your tailnet, allowed or not
tailscaleconnect allow my-phone [--watch]      # allow it (--watch: watch only)
tailscaleconnect remove my-phone               # remove it and end its session
tailscaleconnect accept my-phone --minutes 15  # accept the pending request, for 15 minutes
tailscaleconnect always my-phone               # always accept it, without asking (ask my-phone: ask again)
tailscaleconnect history
```

On desktops other than Omarchy, [a small window](#install) does the same. The Windows and macOS hosts have their own panel, with the
link and its QR code.

### Share the link

<p><img src="docs/tailscaleconnect/widget-partage-en.png" width="320" alt="The popup with the connection link and its QR code (demo data)"></p>

The link is the same for every device: **any device on your tailnet that is on the allow-list** can open it in a
browser (phone, tablet, another PC, any OS), and the PC asks for approval as usual. The widget computes it from
`tailscale status` even while the remote desktop is stopped (the caption then says to switch it on). It does **not**
work for someone outside your tailnet: Tailscale only routes the address to your own devices. In a terminal:

```bash
tailscaleconnect link          # the link
tailscaleconnect link --qr     # the link and a QR code drawn in the terminal
omarchy-shell omarchy.tailscale share   # open the popup on the QR code (bind it to a key if you like)
```

### Your other computers

<p><img src="docs/tailscaleconnect/widget-appareils-en.png" width="320" alt="Machines list with Watch and Connect buttons on a computer running TailscaleConnect (demo data)"></p>

Install TailscaleConnect on each of your computers and every widget becomes a small hub: the computers where it is
running get two buttons, **Watch** and **Connect**. To find them, the widget only tries a TCP connection to port 7443 of each online computer
(Linux, Windows, macOS; phones are skipped). Nothing reaches the other PC's web server, so the probe never triggers an
access request or a journal line over there; TailRemote's own probe (`GET /api/device`) would. The other PC still
decides: this PC must be on its allow-list, and it asks for approval as usual.

```bash
tailscaleconnect computers       # your other computers, and where TailscaleConnect is running
tailscaleconnect watch <name>    # watch one of them live
```

**Watch** shows the other screen live in its own window and touches nothing: no mouse, keyboard, clipboard, file or screen
size is sent. It also leaves whoever is using that computer alone, whereas **Connect** takes over and closes their session.
It works with older hosts too, and needs Chromium, Chrome, Brave, Edge or Vivaldi on this PC. This is a safety for you, not a
right granted by the other PC: to forbid a device from controlling it, set `controle: false` there.

On a phone or tablet, open the link once and use the browser's **Add to Home screen**: the viewer installs as an app
(TailscaleConnect, "TSConnect" under the icon) that opens straight onto that PC. Not tried on a real phone yet.

## Install

**Omarchy / Arch, from a release** (x86_64 or aarch64, checked with `SHA256SUMS.txt`):

```bash
sudo pacman -U tailscaleconnect-*-x86_64.pkg.tar.zst   # from https://github.com/PIWI10/TailscaleConnect/releases
tailscaleconnect-widget                                  # widget in the bar + cut-off shortcut, for your user
omarchy restart shell
```

**Linux Mint 22, Ubuntu 24.04, Debian 13** (and later; amd64 or arm64). Install [Tailscale](https://tailscale.com/download/linux) first, then:

```bash
sudo apt install ./tailscaleconnect_*_amd64.deb          # from https://github.com/PIWI10/TailscaleConnect/releases
sudo tailscale up && sudo tailscale set --operator=$USER   # lets your user publish the link without root
```

Open **TailscaleConnect** from the menu: turn the remote desktop on, allow your phone under **Devices**, and scan the QR code.
Nobody is allowed until you do.

<p><img src="docs/tailscaleconnect/appli-en.png" width="100%" alt="The small window: an access request with the link and its QR code, the devices, a session in progress with the history (demo data)"></p>

The window has the link and its QR code, access requests with their durations, devices, history and **Disconnect everyone**. On Linux Mint
it leaves an icon near the clock, amber when somebody asks to connect and red during a session; KDE shows it too. GNOME has
no such icons: open the window from the menu. The window was checked on Linux Mint, KDE and GNOME, in containers.

**GNOME and KDE** ask once more, with their own sharing window, the first time somebody connects. On GNOME, turn on **Allow
Remote Interaction** before **Share**, otherwise the visitor can only watch. The desktop remembers the answer.

**Omarchy, from source** — requirements: Omarchy (Hyprland), `cmake`, `ninja`, `wayland-protocols`, PipeWire, `libei`, `libxtst`, `libxdamage`, `libxrandr`, Tailscale, `jq`.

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
tailscaleconnect guard                    # allowed devices, pending requests, sessions
tailscaleconnect accept <device>          # accept a pending request without the notification [--minutes N] [--watch] [--always]
tailscaleconnect refuse <device>          # refuse it (no new request for 2 min)
tailscaleconnect disconnect               # close everything now (also Super+Ctrl+Alt+Esc)
tailscaleconnect devices                  # devices of your tailnet, allowed or not (allow / remove <device> to change it)
tailscaleconnect history [n]              # latest sessions and refusals
tailscaleconnect link [--qr]              # connection link for your devices (and its QR code)
tailscaleconnect computers                # your other computers, and where TailscaleConnect runs
tailscaleconnect watch <name>             # watch another computer live, without touching anything
systemctl --user stop tailscaleconnect    # stop
systemctl --user enable tailscaleconnect  # start at login (same as the widget switch; disable to undo)
```

The commands also have French names (`garde`, `accepter`, `couper`…), and both work whatever the language. To pick one yourself:
`TSCONNECT_LANGUE=en` or `TSCONNECT_LANGUE=fr`. The keys of `garde.json` and the journal file stay in French. In the `--json` output, the
keys, `genre` and the states (`etat`) are the same in both languages; the text meant to be read follows the language: `texte`, `raison`,
and `appareil` in `history` when it is this computer ("this PC") or an unknown device.

From the phone (or another machine on the tailnet), open `https://<pc>.<tailnet>.ts.net:7443`. The page waits for
the PC's answer: an "access request" notification offers **Accept**, **Refuse**, **15 min** or **Watch** (50 s to answer; GNOME shows the first three), and the widget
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
- `"sans_demander": true` on a device: always accepted, nothing asked on the PC (`toujours` / `demander` write it). Ignored without
  an `"id"`, and for LAN devices. Refusing it or cutting everything still keeps it out for two minutes.
- `accord_sur_le_pc`: ask on the PC for every new connection (otherwise the allow-list is enough).
- `duree_accord_min`: how long an approval is good for connecting (1 min to 7 days). A session already open goes on after
  that; only a duration chosen when accepting ends it.
- `reseau_local`: allow TailRemote's LAN mode (plain HTTP + token); devices there are named `lan-192-168-1-20`.
- `certificat`: `{"fichier": "…", "cle": "…"}`, only for a tailnet without `ts.net` certificates: the host does the HTTPS
  itself instead of `tailscale serve`. See [Headscale and your own certificate](docs/tailscaleconnect/HEADSCALE.md).
- `verifier_maj`: query `updates.tailremote.com` (re-read every minute).

### Journal: `~/.local/state/tailscaleconnect/journal.jsonl`

One JSON line per event: `demarrage`, `refuse_inconnu`, `empreinte_enregistree`, `empreinte_differente`,
`accord_demande`, `accorde`, `refuse`, `sans_reponse`, `accord_expire`, `session_ouverte`, `session_fermee`, `coupure`,
`session_arretee` (removed, refused or time up), `appareil_autorise`, `appareil_confiance`, `appareil_retire`, `arret`.

```json
{"quand":"2026-12-21T18:25:16+0100","evenement":"accorde","appareil":"my-phone","ip":"100.64.0.9","detail":"notification"}
```

## How it stays close to TailRemote

Everything TailscaleConnect adds lives in its own files, hooked into TailRemote at a handful of points, so upstream
changes can be merged every week with `scripts/tailscaleconnect-amont.sh` (merge, hook check, build, tests, bench).

| Files | Role |
|---|---|
| `linux/src/host/tsconnect_garde.c/.h` | the guard: settings, `tailscale whois`, approvals, view-only, session watch, red border, journal, local `/api/tailscaleconnect/*` routes, sub-commands |
| `web/tsconnect-clavier.js` | reads the touch keyboard: sends the difference at every change (Backspaces, then letters) instead of waiting for whole words |
| `linux/src/host/tsconnect_saisie.c`, `linux/src/input/tsconnect_disposition.c` | types that text with the keys of the PC's own layout, like a physical keyboard |
| `linux/src/host/tsconnect_texte*.c` | characters the layout does not have on one key (ê, œ, emoji…): a fresh Wayland virtual keyboard with its own XKB keymap each time |
| `linux/src/x11/tsconnect_x11.c/.h` | X11 desktops (Linux Mint…): capture (XShm, XDamage), input (XTest), red frame around the screen |
| `linux/src/host/tsconnect_bordure.c` | Hyprland border colour conversion (tested alone, hex only) |
| `linux/src/host/tsconnect_regarder.c/.js` | `watch` sub-command: opens the other PC's page in a separate Chromium window (driven through a pipe, no debugging port) with a script that blocks every input before the page loads |
| `linux/src/host/tsconnect_reglages.c/.h`, `tsconnect_fichiers.c/.h` | the `devices`, `allow`, `remove`, `always`, `ask` and `history` commands: files and output |
| `shared/tsconnect/tsc_liste.c/.h` | what they do, shared by the three hosts: the allow-list rewritten without losing anything else in the file, the journal read back |
| `shared/tsconnect/tsc_langue.c/.h` | English or French: every text is written once with both side by side, `tsc_t("English", "Français")` (`TsLangue.h` on Windows, `TsLangue.swift` on the Mac). `scripts/tailscaleconnect-langue.py` fails CI when a French text has no English |
| `windows/host/TsGardeMenu.cpp`, `macos/.../TsGardeMenu.swift` | devices, history and cut-off in the tray menu |
| `linux/src/host/tsconnect_chromium.c/.h` | recognises Chromium and Electron windows, which need their own way of typing emoji on Wayland |
| `linux/src/host/tsconnect_appareils.c/.h` | `computers` sub-command: online computers of the tailnet, TCP probe of port 7443 (never reaches the other guard) |
| `linux/src/host/tsconnect_tls.c/.h`, `tsconnect_publier.c/.h` | built-in HTTPS relay on the tailnet interface, and the choice between it and `tailscale serve` |
| `linux/src/encoder/tsconnect_gpu.c/.h` | screen image handed to NVENC without leaving the NVIDIA card (dmabuf → OpenGL → CUDA), scaling included |
| `linux/src/host/tsconnect_lien.c/.h` | `link` sub-command: connection link and QR matrix (TailRemote's MiniQr) for the widget and the terminal |
| `web/tsconnect-eveil.js` | keeps the phone screen on during a session |
| `omarchy/piwi.tailscaleconnect/` | the glass bar widget (Omarchy's Tailscale widget, MIT, plus `GlassPopup.qml` and friends) |
| `linux/tests/tailscaleconnect/` | end-to-end guard bench (51 checks, in English and in French), performance bench, Linux Mint / GNOME / KDE benches |
| `linux/packaging/tailscaleconnect/` | per-user install on Omarchy (`installer.sh`), Arch and `.deb` packages, and the small GTK window for other desktops (`appli.py`), which only runs the commands below |

Hooks in TailRemote's code: `tr_host_http.c` (LAN mode refused up front, caller address from the HTTPS relay, guard before API routing),
`tr_host_media.c` (view-only, text input), `tr_host.c` (guard start/stop, update check behind `verifier_maj`),
`main.c` (language, sub-commands including `link`, web folder next to the binary), `tr_capture_hypr.c` (frame pacing), `tr_capture_wayland.c` (buffers on the NVIDIA card), `tr_encoder_nvenc.c` (images from the card), `tr_encoder.c`
(`TSCONNECT_ENCODEUR=nvenc|vaapi`), `tr_portal_session.c` and `tr_portal_eis.c` (GNOME / KDE typing through libei), `tr_input_wayland.c`, `tr_clipboard_wayland.c` and `tr_capture_displays.c` (X11), `tr_tailscale_proxy_peer.c` (test build only), `web/i18n.js`, `web/index.html`, `web/viewer.webmanifest` (app name),
`linux/CMakeLists.txt`.

What TailRemote already checked is kept: Tailscale Funnel requests refused, relay accepted only when owned by root
(`tailscaled`), local key for requests from the PC itself, `Origin` header check, WebRTC candidates limited to tailnet
addresses.

## Under the hood

What happens when a device opens the link (Linux host shown; the Windows and macOS hosts call the same guard):

```mermaid
flowchart LR
  B["Browser<br>phone, tablet, PC"] -->|"WireGuard (Tailscale)"| S["tailscale serve<br>https :7443"]
  S -->|"127.0.0.1:7442<br>relay owned by root"| H["TailHTTP<br>(TailRemote)"]
  H --> G{"TailscaleConnect guard"}
  G -->|"tailscale whois<br>name + StableID"| L["allow-list<br>garde.json"]
  G -->|"new device"| A["Accept / Refuse<br>notification + widget"]
  G -->|"allowed"| W["WebRTC session<br>TailRTC · HEVC · audio · input"]
  W -.->|"red border, journal,<br>Super+Ctrl+Alt+Esc"| P["PC owner"]
```

TailRemote's own diagrams, by Lewis Orton, show the engine TailscaleConnect builds on, on Linux, Windows and macOS:

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/arch-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/arch-light.svg" />
  <img src="docs/assets/arch-dark.svg" width="900" alt="TailRemote architecture diagram (Lewis Orton): any browser connects directly to the host via WebRTC over Tailscale WireGuard, with no relay server" />
</picture>
<br><br>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/stack-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/stack-light.svg" />
  <img src="docs/assets/stack-dark.svg" width="900" alt="TailRemote native stack diagram (Lewis Orton): capture, audio, TailHTTP and TailRTC per platform" />
</picture>
<br><sub>Diagrams © Lewis Orton, from <a href="https://github.com/LewisOrton/tailremote">TailRemote</a> (AGPL-3.0).</sub>
</div>

## Measurements

ROG Strix G16, 2560×1600 screen at 300 Hz driven by the RTX 5080 (NVENC), headless Chromium as viewer:

| Case | Frames/s | Host CPU | Hyprland CPU |
|---|---|---|---|
| TailRemote, still screen | up to ~82 (60 requested) | 14 % of a core | ~35 % |
| TailscaleConnect before 2026-12-22, still screen | 58–62 | 12–17 % | ~35 % |
| Intel VA-API instead of NVENC | 66 | 63 % | ~38 % |

The Intel encoder is ruled out on a PC whose screen is driven by the NVIDIA card: shared buffers allocated on the
Intel chip are refused and capture falls back to CPU copies.

Since 2026-12-22 the image stays on the NVIDIA card from the compositor to the encoder. Same binary, same screen, 6 s per
line, `TSCONNECT_ZERO_COPIE=0` for the old path:

| Stream | Path | Frames/s | Host CPU | Hyprland CPU |
|---|---|---|---|---|
| 2560×1600 | CPU memory | 61 | 10 % | 27 % |
| 2560×1600 | **on the card** | 61 | **4 %** | **17 %** |
| 1600×1000 (scaled) | CPU memory | 61 | 53 % | 26 % |
| 1600×1000 (scaled) | **on the card** | 61 | **3 %** | **16 %** |

Scaling now averages every covered pixel instead of four neighbours, so text stays readable in a small view. Compared
with a real screenshot, the received image went from 31 to 41 dB at 1600×1000 and from 25 to 37 dB at 896×560
(`verifier_image.sh`). If the card or the compositor refuses the buffers, capture goes back to CPU memory by itself.
Checked on an RTX 5080 with Hyprland only.

### TailRemote's engine benchmarks

TailscaleConnect keeps TailRemote's streaming engine (TailRTC, TailHTTP, encoders). The charts below were
**measured and published by Lewis Orton for TailRemote**, mostly on macOS and Windows hosts; they were **not re-run on
this fork**. Details, method and raw data:
[full report](https://tailremote.com/blog/fastest-remote-desktop-benchmark) ·
[benchmark repo](https://github.com/LewisOrton/remote-desktop-benchmark) ·
[TailRTC details](tailrtc/README.md).

<div align="center">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/bench-apps-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/bench-apps-light.svg" />
  <img src="docs/assets/bench-apps-dark.svg" width="900" alt="TailRemote 9-app benchmark at 240 ms RTT, by Lewis Orton" />
</picture>
<br><sub>Nine remote-desktop apps over a 9,500 km, 240 ms link (TailRemote's benchmark).</sub>
<br><br>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/bench-tailrtc-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/bench-tailrtc-light.svg" />
  <img src="docs/assets/bench-tailrtc-dark.svg" width="900" alt="TailRTC vs Google libwebrtc on Apple M3 Pro, by Lewis Orton" />
</picture>
<br><sub>TailRTC vs Google libwebrtc, Apple M3 Pro (TailRemote's benchmark).</sub>
<br><br>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/bench-tailhttp-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/bench-tailhttp-light.svg" />
  <img src="docs/assets/bench-tailhttp-dark.svg" width="900" alt="TailHTTP loopback benchmark on macOS, Windows and Linux, by Lewis Orton" />
</picture>
<br><sub>TailHTTP vs FlyingFox, cpp-httplib and libmicrohttpd (TailRemote's benchmark). Charts © Lewis Orton (AGPL-3.0).</sub>
</div>

## Tests

```bash
cmake -S linux -B linux/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build linux/build
ctest --test-dir linux/build                     # 27 tests (TailRemote's + shared guard + border + text + layout + link + devices + watch + HTTPS relay)
node --test tests/*.test.mjs                     # viewer page, touch keyboard included
linux/tests/tailscaleconnect/banc_garde.sh       # 51 checks of the guard, no browser, nothing on screen
linux/tests/tailscaleconnect/banc_sessions.sh    # real sessions: they end when they should, notification answers
linux/tests/tailscaleconnect/banc_chromium.sh    # phone text and emoji in Chromium, in an invisible sway
linux/tests/tailscaleconnect/compare_encodeurs.sh nvenc 15   # performance bench
linux/tests/tailscaleconnect/verifier_image.sh   # is the received image really the screen? (compared in memory)
linux/tests/tailscaleconnect/headscale/banc_headscale.sh   # 22 checks on a throwaway Headscale tailnet (Docker; 20 without GPU=)
linux/tests/tailscaleconnect/mint/banc_mint.sh   # Linux Mint 22 with its Cinnamon desktop, in a container with no network (Docker)
linux/tests/tailscaleconnect/wayland/banc_wayland.sh gnome   # same for GNOME, or kde (Docker)
```

Also checked for real: a session from an Android phone over the actual tailnet (approval from the notification,
HEVC 2560×1600 at 60 fps, sound), a NAS on the same tailnet identified and refused, cut-off in the middle of a session,
view-only (the real cursor never moves), red border set and restored exactly. The phone keyboard was
checked with the real Gboard (Android emulator) and simulated composition, in an isolated Hyprland session running
fcitx5: foot, kitty (X11), Zen (Firefox), Chromium on Wayland and X11.

## Known limits

| Desktop | What was checked |
|---|---|
| **Omarchy** (Hyprland) | everything, every day, on a real PC |
| **Linux Mint 22** (Cinnamon, X11) | in a container: picture, mouse, AZERTY keys, phone keyboard with emoji, clipboard both ways, view-only, red frame, Accept from the notification; `.deb` install, start from the menu and at login. Not on a real PC yet: sound, several screens, hardware encoding |
| **GNOME 51, KDE Plasma 6.8** (Wayland) | in a container, desktop apps and Chromium: picture, mouse, keys, phone keyboard with emoji, clipboard, view-only; the sharing window on GNOME (KDE's was not seen, its answer was set beforehand). No red frame: the desktop shows its own sharing indicator. Not on a real PC yet |
| **sway** | headless: display list, 30 fps stream, keyboard text, the 46-check guard bench. No red border (notifications only) |

Xfce and MATE use the same X11 code and were not tried. Older GNOME and KDE versions (Ubuntu 24.04, Debian 13) were not tried
either. On KDE, the `.deb` is built with a `libei` too old to send free text: characters missing from the keyboard layout (emoji,
`Ç` on AZERTY) are dropped there; the Arch package types them.

**Windows and macOS hosts exist with the same guard.** The macOS host has been checked on a real Mac, the Windows host in
a Windows 11 virtual machine. Both are unsigned and published as CI artifacts, not as releases. Read
[Windows and macOS hosts](docs/tailscaleconnect/WINDOWS-MACOS.md) first.

- When the desktop hides notifications (full-screen video or game, do not disturb), the access request does not show up:
  it stays open for 50 s in the bar widget and for `tailscaleconnect accept`.
- Emoji typed on the phone in Chromium-based apps on Wayland are right on Hyprland; on sway they come out wrong (Chromium cuts
  the character, and the active window is not known there).
- The link only works inside your tailnet; there is no way to invite someone outside it.
- If TailscaleConnect is killed (SIGKILL) during a session, the border stays red: `hyprctl reload` restores it.
- On Linux with `reseau_local: true`, a visitor holding the token gets the page with the host state before approval (APIs stay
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
