#!/usr/bin/env bash
# TailscaleConnect — installation pour l'utilisateur courant, sans root.
#
#   linux/packaging/tailscaleconnect/installer.sh
#
# Compile en Release, copie le binaire et la page dans ~/.local/opt/tailscaleconnect, crée la commande
# ~/.local/bin/tailscaleconnect et le service utilisateur tailscaleconnect.service SANS l'activer : TailscaleConnect ne
# tourne que quand on le lance (`tailscaleconnect up` ou `systemctl --user start tailscaleconnect`).
set -euo pipefail

RACINE=$(cd "$(dirname "$0")/../../.." && pwd)
DEST="$HOME/.local/opt/tailscaleconnect"
UNITE="$HOME/.config/systemd/user/tailscaleconnect.service"

cmake -S "$RACINE/linux" -B "$RACINE/linux/build" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$RACINE/linux/build" >/dev/null
ctest --test-dir "$RACINE/linux/build" --output-on-failure >/dev/null

mkdir -p "$DEST" "$HOME/.local/bin" "$(dirname "$UNITE")"
install -m 755 "$RACINE/linux/build/tailscaleconnect" "$DEST/tailscaleconnect.nouveau"
mv -f "$DEST/tailscaleconnect.nouveau" "$DEST/tailscaleconnect"
rm -rf "$DEST/web"
cp -a "$RACINE/web" "$DEST/web"
ln -sfn "$DEST/tailscaleconnect" "$HOME/.local/bin/tailscaleconnect"

cat > "$UNITE" <<EOF
[Unit]
Description=TailscaleConnect (bureau à distance par Tailscale, lancé à la demande)
After=graphical-session.target pipewire.service wireplumber.service
PartOf=graphical-session.target

[Service]
Type=simple
ExecStart=$DEST/tailscaleconnect up
Restart=no
TimeoutStopSec=10
NoNewPrivileges=yes
EOF
systemctl --user daemon-reload

# Widget de barre Omarchy (Tailscale + TailscaleConnect en verre), si Omarchy est là.
PLUGINS="$HOME/.config/omarchy/plugins"
SHELLJSON="$HOME/.config/omarchy/shell.json"
if [ -d "$PLUGINS" ]; then
    rm -rf "$PLUGINS/piwi.tailscaleconnect"
    cp -a "$RACINE/omarchy/piwi.tailscaleconnect" "$PLUGINS/piwi.tailscaleconnect"
    if [ -f "$SHELLJSON" ] && command -v jq >/dev/null; then
        if jq -e '[.. | objects | select(.id? == "piwi.tailscaleconnect")] | length > 0' "$SHELLJSON" >/dev/null; then
            :   # déjà dans la barre
        elif jq -e '[.. | objects | select(.id? == "omarchy.tailscale" or .id? == "piwi.tailscale")] | length > 0' "$SHELLJSON" >/dev/null; then
            cp "$SHELLJSON" "$SHELLJSON.avant-tailscaleconnect"
            jq '(.. | objects | select(.id? == "omarchy.tailscale" or .id? == "piwi.tailscale") | .id) |= "piwi.tailscaleconnect"' \
                "$SHELLJSON" > "$SHELLJSON.nouveau" && mv "$SHELLJSON.nouveau" "$SHELLJSON"
            echo "Barre : le widget Tailscale est remplacé par TailscaleConnect (sauvegarde : shell.json.avant-tailscaleconnect)."
        else
            omarchy bar put piwi.tailscaleconnect --section right >/dev/null 2>&1 || true
        fi
    fi
    echo "Widget installé : $PLUGINS/piwi.tailscaleconnect (omarchy restart shell pour le charger)"
fi

echo "TailscaleConnect installé : $DEST"
echo "  lancer  : tailscaleconnect up            (ou systemctl --user start tailscaleconnect)"
echo "  état    : tailscaleconnect garde"
echo "  couper  : tailscaleconnect couper"
echo "  réglages: ~/.config/tailscaleconnect/garde.json (créé au premier lancement, aucun appareil autorisé)"
