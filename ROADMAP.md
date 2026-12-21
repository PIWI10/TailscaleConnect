# Roadmap

TailscaleConnect runs today on **Omarchy (Arch Linux + Hyprland)**, x86_64. The viewer is any browser. The targets
below bring the same guard (allow-list, approval on the PC, view-only, journal, cut-off) to more hosts. Each one has a
"done" line: until it is met, the README does not claim the target.

| # | Target | State | Done when |
|---|---|---|---|
| 1 | **Linux packages** (Arch x86_64 + aarch64, tarball) | **done** (v0.1.0) | a `v*` tag builds and publishes the packages and `SHA256SUMS.txt` from CI, and the x86_64 package installs and passes `banc_garde.sh` on a clean Arch container |
| 2 | **Demo video** | **done** | a ~45 s video (widget + browser view on an Android emulator), demo data only, every frame reviewed; GIF/WebP in the README, MP4 on the release |
| 3 | **Other wlroots compositors** (sway, river…) | **done** (tested under headless sway) | the host captures, injects input and runs the guard under headless sway with no `hyprctl`: every Hyprland-only feature (display list, border, drop target) has a fallback; `banc_garde.sh` passes there |
| 4 | **GNOME and KDE** | planned | capture and input through the desktop portals (ScreenCast + RemoteDesktop, with the portal's own consent dialog) and the guard on top; tested in a nested session |
| 5 | **Windows host** | planned | the guard's decision logic lives in shared C with unit tests run by CI on Windows; the Windows host calls it at every entry point (Tailscale and Direct mode), shows the approval prompt, and CI publishes an **unsigned, untested-on-hardware** build, labelled as such |
| 6 | **macOS host** | planned | same as Windows, for the Swift host, built by CI on macOS; unsigned, labelled as such |

Order: 1 → 2 → 3 → 4 → 5/6. Targets 5 and 6 cannot be run on real hardware here: they ship only once the shared guard
logic is covered by tests on their CI runners, and a half-ported access gate is never published as protective.
