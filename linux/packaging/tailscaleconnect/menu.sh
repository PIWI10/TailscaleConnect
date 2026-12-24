#!/bin/sh
# TailscaleConnect : l'entrée de menu, pour les bureaux sans le widget d'Omarchy (Linux Mint, GNOME, KDE).
dire() { notify-send -a TailscaleConnect -i tailscaleconnect TailscaleConnect "$1"; }
REGLAGES="${XDG_CONFIG_HOME:-$HOME/.config}/tailscaleconnect/garde.json"
lancer() {      # le service ne connaît pas toujours l'écran de la session : on le lui donne
  for v in DISPLAY XAUTHORITY WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE; do
    if printenv "$v" >/dev/null; then systemctl --user import-environment "$v"; fi
  done
  systemctl --user start tailscaleconnect
}
case "$1" in
  lancer) lancer ;;
  basculer)
    if systemctl --user is-active -q tailscaleconnect; then
      systemctl --user stop tailscaleconnect && dire "Bureau à distance arrêté. Personne ne peut se connecter."
    elif lancer; then
      dire "Bureau à distance en marche. Les appareils autorisés peuvent demander l'accès."
    else
      dire "Impossible de démarrer : journalctl --user -u tailscaleconnect"
    fi ;;
  lien)
    url=$(tailscaleconnect lien --json | jq -r 'select(.pret) | .url // empty')
    [ -n "$url" ] || { dire "Pas de lien : Tailscale est-il connecté ?"; exit 1; }
    if [ -n "$WAYLAND_DISPLAY" ]; then printf %s "$url" | wl-copy; else printf %s "$url" | xclip -selection clipboard; fi
    dire "Lien copié : $url" ;;
  couper) if tailscaleconnect couper >/dev/null 2>&1; then dire "Toutes les sessions sont coupées."; else dire "TailscaleConnect ne tourne pas."; fi ;;
  demarrage)      # Cinnamon n'active pas graphical-session.target : l'ouverture de session standard, comprise partout
    a="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/tailscaleconnect.desktop"
    if [ -f "$a" ]; then rm -f "$a" && dire "Ne se lancera plus à l'ouverture de session."; else
      mkdir -p "$(dirname "$a")" && printf '[Desktop Entry]\nType=Application\nName=TailscaleConnect\nExec=/usr/share/tailscaleconnect/menu.sh lancer\n' > "$a" &&
        dire "Se lancera à chaque ouverture de session."
    fi ;;
  reglages) [ -f "$REGLAGES" ] || { dire "Lance TailscaleConnect une fois pour créer les réglages."; exit 1; }; xdg-open "$REGLAGES" ;;
esac
