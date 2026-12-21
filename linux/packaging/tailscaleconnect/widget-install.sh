#!/usr/bin/env bash
# TailscaleConnect — installe le widget de barre Omarchy et le raccourci de coupure, pour l'utilisateur courant.
#
#   widget-install.sh [dossier du widget] [chemin de la commande tailscaleconnect]
#
# Appelé par installer.sh (depuis le dépôt) et installé par le paquet Arch sous `tailscaleconnect-widget`.
# Copie le widget dans ~/.config/omarchy/plugins/piwi.tailscaleconnect, le met à la place du widget Tailscale dans
# la barre (sauvegarde de shell.json), ajoute Super+Ctrl+Alt+Échap = tout couper (sauvegarde de bindings.lua).
set -euo pipefail

ICI=$(cd "$(dirname "$0")" && pwd)
SOURCE=${1:-}
COMMANDE=${2:-$(command -v tailscaleconnect || echo "$HOME/.local/bin/tailscaleconnect")}
if [ -z "$SOURCE" ]; then
    for c in "$ICI/../../../omarchy/piwi.tailscaleconnect" /usr/share/tailscaleconnect/omarchy/piwi.tailscaleconnect; do
        [ -f "$c/manifest.json" ] && SOURCE=$c && break
    done
fi
[ -n "$SOURCE" ] && [ -f "$SOURCE/manifest.json" ] || { echo "Widget introuvable." >&2; exit 1; }

PLUGINS="$HOME/.config/omarchy/plugins"
SHELLJSON="$HOME/.config/omarchy/shell.json"
if [ ! -d "$PLUGINS" ]; then
    echo "Omarchy non détecté ($PLUGINS absent) : widget non installé."
    exit 0
fi

rm -rf "$PLUGINS/piwi.tailscaleconnect"
cp -a "$SOURCE" "$PLUGINS/piwi.tailscaleconnect"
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

# Raccourci de coupure Super+Ctrl+Alt+Échap (configuration Lua de Hyprland d'Omarchy), une seule fois.
BINDINGS="$HOME/.config/hypr/bindings.lua"
if [ -f "$BINDINGS" ] && ! grep -q "tailscaleconnect couper" "$BINDINGS"; then
    if grep -q 'SUPER + CTRL + ALT + ESCAPE' "$BINDINGS"; then
        echo "Raccourci non ajouté : Super+Ctrl+Alt+Échap est déjà pris dans $BINDINGS."
    else
        cp "$BINDINGS" "$BINDINGS.avant-tailscaleconnect"
        cat >> "$BINDINGS" <<EOF

-- TailscaleConnect : Super+Ctrl+Alt+Échap ferme toutes les sessions de bureau à distance tout de suite.
o.bind("SUPER + CTRL + ALT + ESCAPE", "TailscaleConnect : tout couper", "sh -c '$COMMANDE couper && notify-send -a TailscaleConnect TailscaleConnect \"Toutes les sessions sont coupées.\"'")
EOF
        hyprctl reload >/dev/null 2>&1 || true
        echo "Raccourci ajouté : Super+Ctrl+Alt+Échap = tout couper (sauvegarde : bindings.lua.avant-tailscaleconnect)."
    fi
fi
