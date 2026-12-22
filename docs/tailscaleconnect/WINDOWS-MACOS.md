# Windows and macOS hosts

> **macOS: runs on a real Mac** (Apple Silicon, macOS 27, 2026-12-22). **Windows: built and tested by CI, never run on a
> real PC.** Neither is signed. Do not rely on the Windows host to protect a computer until you have checked it yourself. If
> you try one, an issue saying what worked is very welcome.

The Linux, Windows and macOS hosts take their decisions in the same C file, `shared/tsconnect/tsc_garde.c`. Allow-list,
approval on the computer, pinned Tailscale identity, view-only devices, LAN mode closed and journal work the same way.

## What CI checks

| | Windows | macOS |
|---|---|---|
| Shared decisions (364 checks) | yes | yes, with ASan/UBSan |
| Real HTTP server of the host, made-up tailnet | `tests/windows/test_garde.py` | `GardeTests.swift` |
| TailRemote's own tests, guard running | yes | yes |
| Prompt and red banner | visible on screen and clicked (`tests/windows/test_fenetres.py`) | opened and answered by code (`GardeTests.swift`) |
| Real session: Tailscale, capture, keyboard, sound | **no** | not by CI, see below |

## What was checked on a real Mac

A Mac mini with no monitor, reached from Linux over Tailscale:

- picture at 1920×1080, 40 to 55 frames per second, direct connection; mouse and French keyboard; remote unlock; virtual
  display with nothing plugged in; red banner; clean cut-off;
- a device missing from the list is refused everywhere (page, scripts, API), and the app's own port cannot be reached from
  the network;
- for the approved device too, settings, LAN mode, peers, updates and guard commands are refused, even with a forged header.

Not checked on it: sound, view-only during a real session, and answering the approval window by hand.

## Get it

Open the latest green run in [Actions](https://github.com/PIWI10/TailscaleConnect/actions) and download the artifact (a
GitHub account is needed; artifacts expire):

- **Build Windows (Unsigned)**: `windows-x64-unsigned-packages`. SmartScreen warns because nothing is signed.
- **CI Checks**: `macos-unsigned-app` (Apple Silicon). Gatekeeper blocks it until you allow it in *Privacy & Security*.

The app is still called TailRemote on both systems. Do not install it next to the original: they share their settings.

## Settings

| | File |
|---|---|
| Windows | `C:\ProgramData\TailRemote\garde.json` |
| macOS | `~/Library/Application Support/TailRemote/garde.json` |

The list is empty at first, so nobody gets in. Add your phone by its Tailscale name; the change applies at once:

```json
{
  "appareils": { "my-phone": { "controle": true }, "my-tablet": { "controle": false } },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false
}
```

`controle: false` means view-only. The journal, `journal.jsonl`, is in the same folder.

A request opens a window on the computer: **No** is the default, and no answer within 50 s refuses it. During a session a
red banner names the device; clicking it closes everything. In a terminal:
`tailremote garde`, `tailremote accepter <name>`, `tailremote refuser <name>`, `tailremote couper`.

## Differences from Linux

- The window and the banner are in French only.
- No bar widget, QR code or list of your other computers, and no built-in HTTPS for Headscale: Tailscale is needed.
- Updating an unsigned Mac app can make macOS ask again for Screen Recording and Accessibility. Do it in front of the Mac,
  not remotely: without them there is no picture to click on.
- A locked computer cannot show the request, so nobody new gets in. A device approved less than `duree_accord_min` ago
  still does.
- TailRemote's updater is turned off: it would install the original, which has no guard. Update by hand.
- The host no longer adds itself to startup; turn that on in its settings.
- A view-only device does not receive the clipboard.
- Windows: installing the virtual display driver downloads it from GitHub, or from dl.tailremote.com if GitHub fails, and
  checks its SHA-256. The first installation can only be started on the PC.
