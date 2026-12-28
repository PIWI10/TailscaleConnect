# piwi.tailscaleconnect — the glass bar widget

Omarchy's Tailscale widget (`omarchy.tailscale`, MIT, original README in [`README.omarchy.md`](README.omarchy.md)),
redrawn as glass and extended with TailscaleConnect's remote desktop. Installed by
`linux/packaging/tailscaleconnect/installer.sh`; see the [main README](../../README.md#the-bar-widget) for what it shows.

| File | Role |
|---|---|
| `GlassPopup.qml` | the glass popup: tailnet card, remote desktop card (requests, sessions, disconnect everyone, share row with the link and a QR code drawn on a `Canvas`), machines |
| `GlassButton.qml`, `GlassSwitch.qml`, `Icons.js` | pill buttons, switch, Nerd Font glyphs |
| `TailscaleConnectService.qml` | TailscaleConnect state (`tailscaleconnect garde --json`: every 30 s, every 2 s with the popup open, a pending request or a session), connection link and QR matrix (`tailscaleconnect lien --json`, read when the popup opens, checked before use), other computers where TailscaleConnect runs (`tailscaleconnect appareils --json`, TCP probe only; **Connect** opens the checked URL with `xdg-open`, **Watch** runs `tailscaleconnect regarder`), and actions run as argument arrays (no shell, device names checked) |
| `i18n/en.json`, `i18n/fr.json` | every text of the popup, read through Omarchy's `Commons.Translations`: it follows the language picked in Omarchy, and the commands are asked to answer in the same one |
| `Panel.qml` | Omarchy's, plus the glass pill, the popup, the service and IPC (`toggle` / `open` = popup, `share` = popup with the QR code shown, `advanced` = original panel); every addition is marked `piwi :` and collected in `tailscaleconnect-panel.patch` |
| `Service.qml`, `Model.js`, `TailscaleIcon.qml` | Omarchy's, unchanged |

All text coming from commands is cleaned and shown as `PlainText`. The blur stays inside the card (a full-screen blur
makes the desktop lag). After editing the QML: `omarchy restart shell` (the shell caches QML).

**Demo mode** (README screenshots): `echo 1 > ~/.config/tailscaleconnect/demo`, then `omarchy restart shell`. The PC
name, address, machines and the shared link (`https://atelier.exemple.ts.net:7443`) become fictional. Remove the file and restart the shell to go back.

## Carrying Omarchy updates over

The widget is a frozen copy: Omarchy's later changes to its Tailscale widget do not reach it on their own.

```bash
cd /tmp && omarchy plugin clone omarchy.tailscale        # fresh copy in ~/.config/omarchy/plugins/piwi.tailscale
cd ~/.config/omarchy/plugins/piwi.tailscale
patch -p1 < ~/Projects/TailscaleConnect/omarchy/piwi.tailscaleconnect/tailscaleconnect-panel.patch
# then copy Panel.qml, Service.qml, Model.js, TailscaleIcon.qml back into omarchy/piwi.tailscaleconnect/,
# remove ~/.config/omarchy/plugins/piwi.tailscale, and run the installer again.
```

If the patch no longer applies, redo the additions by hand (look for `piwi :` in the old `Panel.qml`).
