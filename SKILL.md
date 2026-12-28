# TailscaleConnect — agent skill

TailscaleConnect (https://github.com/PIWI10/TailscaleConnect, AGPL-3.0) is a hardened fork of TailRemote for Linux
(Omarchy first; also Linux Mint, GNOME, KDE): remote desktop over Tailscale with a device allow-list, Accept / Refuse on the PC, view-only
devices and a glass bar widget. The viewer is any browser on a device of the same tailnet.

## Install (Omarchy)

1. Check: `hyprctl version`, `tailscale status`, `pacman -Q cmake ninja wayland-protocols jq`.
2. `git clone https://github.com/PIWI10/TailscaleConnect && cd TailscaleConnect`
3. `linux/packaging/tailscaleconnect/installer.sh` (builds, runs the tests, installs for the current user, swaps the
   bar widget; nothing as root), then `omarchy restart shell`.
4. Tell the user to turn on **HTTPS Certificates** in https://login.tailscale.com/admin/dns if `tailscale cert` fails.
5. Add the viewing device **only when the user names it**: `tailscaleconnect devices` gives the names, then
   `tailscaleconnect allow <device>` (`--watch`: watch only). Never add every device.

## Install (Linux Mint 22, Ubuntu 24.04, Debian 13)

`sudo apt install ./tailscaleconnect_<version>_amd64.deb` from the releases, then `sudo tailscale set --operator=$USER`. Start it
from the menu (a small window: link, QR code, requests, devices, history) or with `systemctl --user start tailscaleconnect`. Steps 4 and 5 above apply. On GNOME the first connection
opens the desktop's sharing window: the user must turn on **Allow Remote Interaction** there, then **Share**.

## Use

- Start / stop: `tailscaleconnect up`, `systemctl --user start|stop tailscaleconnect`, or the widget switch.
- `tailscaleconnect devices`, `allow`, `remove`, `always`, `ask`, `history` (allow-list and journal; add `--json` to `devices` and `history`).
- `tailscaleconnect guard` (state), `accept <device>`, `refuse <device>`, `disconnect` (close everything).
- Messages are in the system's language, French or English. In `--json` output, rely on the keys, `genre` and `etat`, which never change;
  `texte`, `raison`, and `appareil` in `history` (this computer, or an unknown device) follow the language. Versions before 0.7.0 only know the French
  names (`liste`, `autoriser`, `garde`, `accepter`, `couper`…), which still work.
- `tailscaleconnect link` prints the connection link (`--qr`: also a QR code in the terminal, `--json`: link and QR matrix). It only works for allowed devices on the same tailnet.
- `tailscaleconnect computers [--json]` lists the other online computers of the tailnet and whether TailscaleConnect runs there (TCP probe of port 7443 only, never an HTTP request to the other guard).
- `tailscaleconnect watch <name>` shows another computer live in its own window without touching it or closing the session
  of whoever uses it. Prefer it to opening the link, which takes over.
- The viewer opens `https://<pc>.<tailnet>.ts.net:7443`; the PC must accept the request.

## Windows and macOS

Hosts with the same guard exist but are unsigned; the Windows one has only been run in a virtual machine: read
`docs/tailscaleconnect/WINDOWS-MACOS.md`, and tell the user before installing one. The command there is `tailscaleconnect`
(`guard`, `accept`, `refuse`, `disconnect`). Never install TailRemote's own releases over them: they have no guard.

## Rules for agents

- Never enable the service at login unless the owner asks for it, never turn off `accord_sur_le_pc`, never use
  `always` / `toujours` or `--always` / `--toujours` (accept a device without asking), never set `reseau_local` to `true`, and never
  add a device to the allow-list unless the user explicitly asks.
- Never accept an access request on the user's behalf.
