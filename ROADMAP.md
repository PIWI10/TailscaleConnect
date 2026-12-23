# Roadmap

TailscaleConnect runs today on **Omarchy (Arch Linux + Hyprland)**, x86_64. The viewer is any browser. The targets
below bring the same guard (allow-list, approval on the PC, view-only, journal, cut-off) to more hosts. Each one has a
"done" line: until it is met, the README does not claim the target.

| # | Target | State | Done when |
|---|---|---|---|
| 1 | **Linux packages** (Arch x86_64 + aarch64, tarball) | **done** (since v0.1.0) | a `v*` tag builds and publishes the packages and `SHA256SUMS.txt` from CI, and the x86_64 package installs and passes `banc_garde.sh` on a clean Arch container |
| 2 | **Demo video** | **done** | a ~45 s video (widget + browser view on an Android emulator), demo data only, every frame reviewed; GIF/WebP in the README, MP4 on the release |
| 3 | **Other wlroots compositors** (sway, river…) | **done** (tested under headless sway) | the host captures, injects input and runs the guard under headless sway with no `hyprctl`: every Hyprland-only feature (display list, border, drop target) has a fallback; `banc_garde.sh` passes there |
| 4 | **GNOME and KDE** | in progress | capture and input through the desktop portals (ScreenCast + RemoteDesktop, with the portal's own consent dialog) and the guard on top; tested in a nested session |
| 5 | **Windows host** | **works in a Windows 11 virtual machine** (2026-12-23), unsigned | the guard's decision logic lives in shared C with unit tests run by CI on Windows; the Windows host calls it at every entry point (Tailscale and Direct mode), shows the approval prompt, and CI publishes an **unsigned, untested-on-hardware** build, labelled as such |
| 6 | **macOS host** | **works on a real Mac** (2026-12-22), unsigned | same as Windows, for the Swift host, built by CI on macOS; unsigned, labelled as such |

Also done on 2026-12-22, outside the targets: watching another computer without touching it, a mode that does not need Tailscale Inc.
([Headscale](docs/tailscaleconnect/HEADSCALE.md)) and capture that stays on the NVIDIA card.

Target 5 has not been run on a physical PC yet: see [Windows and macOS hosts](docs/tailscaleconnect/WINDOWS-MACOS.md)
for what CI checks and what nobody has tried yet. Both stay CI artifacts, not releases.

## Notes for target 4 (GNOME and KDE)

- Test setup (2026-12-21): `gnome-shell` 51 + `mutter`, `kwin` 6.8 and their portals installed on the dev machine.
  Hyprland keeps its own portals (`hyprland-portals.conf`: `hyprland;gtk`).
- Headless GNOME in an isolated D-Bus session works: `dbus-run-session -- gnome-shell --headless --wayland
  --virtual-monitor 1280x800` exposes `org.gnome.Mutter.ScreenCast` (v4) and `org.gnome.Mutter.RemoteDesktop` (v1).
- `xdg-desktop-portal` started inside that bus also D-Bus-activates the Hyprland backend: the test must pin
  `XDG_CURRENT_DESKTOP=GNOME` and a `gnome-portals.conf`, or talk to Mutter directly.
- Design: capture = ScreenCast session → PipeWire stream (fd from the portal or Mutter) → existing encoder;
  input = RemoteDesktop `NotifyPointerMotionAbsolute` / `NotifyPointerButton` / `NotifyKeyboardKeycode`.
  Production goes through the portal (its consent dialog is part of the protection); the headless test may use
  Mutter's API directly because nobody can click the dialog there.
