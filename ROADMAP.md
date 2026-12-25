# Roadmap

TailscaleConnect runs today on **Omarchy (Arch Linux + Hyprland)**, and on Linux Mint, GNOME, KDE and sway. The viewer is any browser. The targets
below bring the same guard (allow-list, approval on the PC, view-only, journal, cut-off) to more hosts. Each one has a
"done" line: until it is met, the README does not claim the target.

| # | Target | State | Done when |
|---|---|---|---|
| 1 | **Linux packages** (Arch x86_64 + aarch64, tarball) | **done** (since v0.1.0) | a `v*` tag builds and publishes the packages and `SHA256SUMS.txt` from CI, and the x86_64 package installs and passes `banc_garde.sh` on a clean Arch container |
| 2 | **Demo video** | **done** | a ~45 s video (widget + browser view on an Android emulator), demo data only, every frame reviewed; GIF/WebP in the README, MP4 on the release |
| 3 | **Other wlroots compositors** (sway, river…) | **done** (tested under headless sway) | the host captures, injects input and runs the guard under headless sway with no `hyprctl`: every Hyprland-only feature (display list, border, drop target) has a fallback; `banc_garde.sh` passes there |
| 4 | **GNOME, KDE and Linux Mint** | **done** (v0.3.0, in containers) | capture and input through the desktop portals on GNOME and KDE (their own consent dialog included), through X11 on Linux Mint, with the guard on top; `banc_wayland.sh gnome`, `banc_wayland.sh kde` and `banc_mint.sh` pass; a `.deb` installs on Mint 22. Still to do: a real PC |
| 5 | **Windows host** | **works in a Windows 11 virtual machine** (2026-12-23), unsigned | the guard's decision logic lives in shared C with unit tests run by CI on Windows; the Windows host calls it at every entry point (Tailscale and Direct mode), shows the approval prompt, and CI publishes an **unsigned, untested-on-hardware** build, labelled as such |
| 6 | **macOS host** | **works on a real Mac** (2026-12-22), unsigned | same as Windows, for the Swift host, built by CI on macOS; unsigned, labelled as such |

Also done in v0.6.0: a security review by fresh eyes and its fixes, devices that are always accepted, approvals for a chosen time or to watch
only on Windows and macOS (command line).

Also done in v0.5.0: a small window with the link, its QR code, requests, devices and history on Linux Mint, KDE and GNOME.

Also done in v0.4.0: devices managed from the widget and the command line, approvals for a chosen time or to watch only, history,
emoji in Chromium.

Also done on 2026-12-22, outside the targets: watching another computer without touching it, a mode that does not need Tailscale Inc.
([Headscale](docs/tailscaleconnect/HEADSCALE.md)) and capture that stays on the NVIDIA card.

Target 5 has not been run on a physical PC yet: see [Windows and macOS hosts](docs/tailscaleconnect/WINDOWS-MACOS.md)
for what CI checks and what nobody has tried yet. Both stay CI artifacts, not releases.

## Next

- **v0.7.0, Windows and macOS as real releases**: sound and Tailscale checked on Windows, a physical PC, safe updates.
- **v1.0**: a review of what the first one left out: X11 input, the GNOME and KDE portal code, Windows remote unlock, the macOS helper,
  the installer, TailRTC and the HTTP parser.
