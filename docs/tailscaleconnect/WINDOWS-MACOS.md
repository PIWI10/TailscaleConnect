# Windows and macOS hosts

> **macOS: runs on a real Mac** (Apple Silicon, macOS 27, 2026-12-22). **Windows: runs in a real Windows 11
> virtual machine** (2026-12-23), not yet on a physical PC. Neither is signed. If you try one, an issue saying what worked is
> very welcome.
>
> **With v0.3.0** (TailRemote 2.4): the Windows host was tried again in the virtual machine on 2026-12-24 (approval, picture, keys,
> phone text in bursts, clipboard, view-only, cut-off). The macOS host was only built and unit-tested on the real Mac: no session yet.
>
> **With v0.6.0**: the Windows host was tried again in the virtual machine on 2026-12-25: a request or a file held back does not survive a
> cut-off, letters do not answer the approval window, `--duree` and `--regarder`, a whole session. On the Mac: 52 guard and server tests.
> Known limit: on a very busy computer, Windows 11's Notepad can drop or repeat characters typed from the phone (v0.3.0 to v0.5.0 too).
>
> **Since then** (2026-12-26, on the way to v0.7.0): the tray menu and its commands were used in the Windows virtual machine, with real clicks,
> and tested by code on the real Mac.
>
> **English version** (2026-12-29): compiled piece by piece on Linux only, the Mac menu and requests run there against a stand-in. Not built
> nor run yet on Windows or on a Mac.

The Linux, Windows and macOS hosts take their decisions in the same C file, `shared/tsconnect/tsc_garde.c`. Allow-list,
approval on the computer, pinned Tailscale identity, view-only devices, LAN mode closed and journal work the same way.

## What CI checks

| | Windows | macOS |
|---|---|---|
| Shared decisions (same test on the three systems) | yes | yes, with ASan/UBSan |
| Real HTTP server of the host, made-up tailnet | `tests/windows/test_garde.py` | `GardeTests.swift` |
| TailRemote's own tests, guard running | yes | yes |
| Prompt and red banner | visible on screen and clicked (`tests/windows/test_fenetres.py`) | opened and answered by code (`GardeTests.swift`) |
| Real session: capture, keyboard, clipboard | not by CI, see below | not by CI, see below |

## What was checked on a real Mac

A Mac mini with no monitor, reached from Linux over Tailscale:

- picture at 1920×1080, 40 to 55 frames per second, direct connection; mouse and French keyboard; remote unlock; virtual
  display with nothing plugged in; red banner; clean cut-off;
- a device missing from the list is refused everywhere (page, scripts, API), and the app's own port cannot be reached from
  the network;
- for the approved device too, settings, LAN mode, peers, updates and guard commands are refused, even with a forged header;
- sound; view-only during a session (keys, clicks and copied text blocked); the approval window on screen, answered with
  `tailscaleconnect accepter`.

Not checked on it: clicking the approval window by hand.

## What was checked in a Windows 11 virtual machine

Windows 11 Pro in French, no graphics card, reached over the local network (LAN mode, opened on purpose for the test):

- the host starts with an empty list, approval required and LAN mode closed; a device off the list is refused even with the
  right token, and the refusal is in the journal;
- the request opens in front of the active window with **No** as the default, closes by itself after 50 s, and names what is
  asked (control, or view only);
- picture, mouse, French keyboard (accents, `@`, `€`, dead keys), phone keyboard with corrections and emoji, clipboard;
- view-only, switched on during a session: clicks, keys, injected text and forbidden routes do nothing, and copied text is not
  sent;
- one click on the red banner closes the session and withdraws the approval;
- `tailscaleconnect accepter` answers instead of the window, which then closes;
- installer and uninstaller: SmartScreen warns first; removing takes away the service, firewall rules and shortcuts, and
  keeps `garde.json` and the journal in `C:\ProgramData\TailscaleConnect`;
- with remote unlock turned on: a request on a locked PC shows nothing on the lock screen and is refused after 50 s; an
  already approved device sees the lock screen and can type there; a restart withdraws every approval. A program running in
  your session cannot click **Yes** for you.

Not checked: Tailscale on Windows, a graphics card, sound (the machine had no sound card). Microsoft Defender did not object
to the program.

## Get it

Open the latest green run in [Actions](https://github.com/PIWI10/TailscaleConnect/actions) and download the artifact (a
GitHub account is needed; artifacts expire):

- **Build Windows (Unsigned)**: `windows-x64-unsigned-packages`. SmartScreen warns because nothing is signed.
- **Take a build from 2026-12-25 or later**: older ones miss the fixes of the [security review](../../SECURITY.md).
- **CI Checks**: `macos-unsigned-app` (Apple Silicon). Gatekeeper blocks it until you allow it in *Privacy & Security*.

Since v0.7.0 the app has its own name, folders, service and identifier: **TailscaleConnect**. It can be installed next to the original
TailRemote, but the two cannot run at the same time: they use the same Tailscale port. Test builds from before were called TailRemote:
uninstall them, and copy `garde.json` from the old `TailRemote` folder if you want to keep your list. On a Mac, Screen Recording and
Accessibility have to be allowed again.

## Settings

| | File |
|---|---|
| Windows | `C:\ProgramData\TailscaleConnect\garde.json` |
| macOS | `~/Library/Application Support/TailscaleConnect/garde.json` |

The list is empty at first, so nobody gets in. Right-click the icon near the clock (Windows) or click the one in the menu bar (Mac), then
**Devices**: allow a device of your tailnet, choose what it may do, always accept it, or remove it. The same menu shows the history
and **Disconnect everyone**. It is all in this file too, read again at once:

```json
{
  "appareils": { "my-phone": { "controle": true }, "my-tablet": { "controle": false } },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false
}
```

`controle: false` means view-only. `"sans_demander": true` next to the device's Tailscale `"id"` lets it in without asking
(**Always accept**). The journal, `journal.jsonl`, is in the same folder.

A request opens a window on the computer: **No** is the default, and no answer within 50 s refuses it. On a Mac, a box, off
by default, always accepts the device. During a session a
red banner names the device; clicking it closes everything. In a terminal:
`tailscaleconnect guard`, `tailscaleconnect accept <name>` (`--minutes 15` for 15 minutes, `--watch` to watch only), `tailscaleconnect refuse <name>`, `tailscaleconnect disconnect`,
`tailscaleconnect devices`, `allow`, `remove`, `always`, `ask`, `history`. The French names (`garde`, `accepter`…) work too.

Windows, menu, banner and commands are in English, or in French when Windows or macOS is.

## Differences from Linux

- A menu instead of a widget, no QR code or list of your other computers, and no built-in HTTPS for Headscale: Tailscale is needed.
- Updating an unsigned Mac app can make macOS ask again for Screen Recording and Accessibility. Do it in front of the Mac,
  not remotely: without them there is no picture to click on.
- A locked computer cannot show the request, so nobody new gets in. A device approved less than `duree_accord_min` ago
  still does.
- TailRemote's updater is turned off: it would install the original, which has no guard. Update by hand.
- The host no longer adds itself to startup; turn that on in its settings. On Windows, **remote unlock** installs a system
  service that also starts with the PC: it is off unless you tick it.
- A view-only device does not receive the clipboard.
- Windows: installing the virtual display driver downloads it from GitHub, or from dl.tailremote.com if GitHub fails, and
  checks its SHA-256. The first installation can only be started on the PC.
