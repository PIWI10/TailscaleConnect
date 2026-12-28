# Security policy

TailscaleConnect is a remote desktop: whoever gets in controls the computer. Its security model:

- **Tailscale mode (default).** The host listens on `127.0.0.1` only and is published to the tailnet by
  `tailscale serve` over HTTPS. Requests are accepted only through `tailscaled` (root-owned relay), and only from
  devices on the allow-list (`~/.config/tailscaleconnect/garde.json`), identified with `tailscale whois` and pinned to
  their Tailscale StableID on first contact. By default every new connection needs an **Accept** on the PC.
- **Built-in HTTPS** (`certificat` in `garde.json`, for Headscale): replaces `tailscale serve`. It listens only on the
  tailnet addresses, bound to the tailnet interface; the caller's address comes from the socket, never from a header, and
  goes through the same guard. See [HEADSCALE.md](docs/tailscaleconnect/HEADSCALE.md).
- **LAN mode** (plain HTTP + token, inherited from TailRemote) is refused until `reseau_local` is set to `true`.
- **During a session**: red window border (Hyprland), red frame (X11) or the desktop's own sharing indicator (GNOME, KDE),
  notifications, journal (`~/.local/state/tailscaleconnect/journal.jsonl`),
  and `tailscaleconnect disconnect` closes everything and revokes approvals. A session also ends when its device is refused or removed
  from the list, or when the time chosen on approval is up. On Windows and macOS too.
- **Same guard on every host**: the decisions live in one C file (`shared/tsconnect/tsc_garde.c`), used by the Linux, Windows
  and macOS hosts. The macOS host was also checked on a real Mac; the Windows host in a Windows 11 virtual machine: see
  [WINDOWS-MACOS.md](docs/tailscaleconnect/WINDOWS-MACOS.md).
- **Always accept** is off by default and set per device. It needs the device's Tailscale StableID in `garde.json`, never applies over the
  LAN mode, and does not survive a refusal or a cut for two minutes. It trades the prompt for trust in that device: a phone stolen unlocked
  gets in, so remove it from the list (or from the tailnet) at once.
- **Reserved to the computer itself**, even for an approved device: updates, settings, LAN mode, peer list, guard commands,
  and the first installation of the Windows virtual display driver.
- **GNOME and KDE** add their own sharing window the first time; a remembered answer there never replaces the guard.
- **No telemetry**: no calls to tailremote.com on Linux unless `verifier_maj` is turned on. On Windows and macOS TailRemote's
  updater is off (it would replace this host with one that has no guard). On Windows, installing the virtual display driver
  from the panel downloads it from GitHub, then from dl.tailremote.com if GitHub fails (checked by SHA-256).

## Review of December 2026

Two fresh readers went through the guard and the hosts before v0.6.0. Fixed: a request accepted earlier and held back could finish after a
cut or a refusal; a request waiting for an answer went through with full rights when the answer was **Watch**; refusing or cutting had no
effect when the PC does not ask; a view-only device could take the place of the one in control; with your own
certificate (Headscale mode), a device could pass for another one; on macOS, an unidentified local program could
speak for a device; on Windows, typing the letter O answered the approval box. **Releases up to v0.5.0 are
affected: update.** On macOS, one of them was fixed only on the evening of 2026-12-25: a device accepted to watch could still read the
clipboard once. Windows and macOS test builds older than that are affected too.

Not reviewed: X11 input, most of the GNOME and KDE portal code, Windows remote unlock, the macOS helper, the installer, TailRTC and the HTTP
parser. These readers were AI models, not an outside audit.

## Supported versions

Only the latest commit on `main` and the latest release.

## Reporting a vulnerability

Please do not open a public issue. Use
[GitHub private vulnerability reporting](https://github.com/PIWI10/TailscaleConnect/security/advisories/new).
For vulnerabilities in TailRemote's own engine (WebRTC, HTTP server, encoders), please also report them upstream to
[TailRemote](https://github.com/LewisOrton/tailremote/security/advisories/new).

Never attach memory dumps or logs that contain device names, tailnet names or IP addresses to a public issue.
