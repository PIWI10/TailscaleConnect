#!/bin/bash
set -eu
cd "$(dirname "$0")"
./build.sh
app="$HOME/Applications/TailscaleConnect.app"
mkdir -p "$HOME/Applications"
if [[ -e "$app" ]] && [[ "$(defaults read "$app/Contents/Info" CFBundleIdentifier)" != io.github.piwi10.tailscaleconnect ]]; then
    echo "Another app occupies $app." >&2
    exit 1
fi
rsync -a --delete .build/TailscaleConnect.app/ "$app/"
codesign --verify --deep --strict "$app"

cli_target="$app/Contents/MacOS/TailscaleConnect"
if [[ -d /opt/homebrew/bin && -w /opt/homebrew/bin ]]; then
    ln -sf "$cli_target" /opt/homebrew/bin/tailscaleconnect
    printf 'Installed %s (CLI: /opt/homebrew/bin/tailscaleconnect)\n' "$app"
else
    mkdir -p "$HOME/.local/bin"
    ln -sf "$cli_target" "$HOME/.local/bin/tailscaleconnect"
    printf 'Installed %s (CLI: %s/.local/bin/tailscaleconnect)\n' "$app" "$HOME"
fi
