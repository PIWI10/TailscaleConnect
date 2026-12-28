#!/bin/sh
# TailscaleConnect : l'entrée de menu, pour les bureaux sans le widget d'Omarchy (Linux Mint, GNOME, KDE).
# La règle de tsc_langue.c : français si le système est en français, anglais sinon.
langue=${TSCONNECT_LANGUE:-}
if [ -z "$langue" ]; then
  langue=${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}
  case "$langue" in ""|C|C.*|POSIX) ;; *) langue=${LANGUAGE:-$langue} ;; esac
fi
case "$langue" in fr|fr[_.@:-]*) langue=fr ;; *) langue=en ;; esac
t() { if [ "$langue" = fr ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }      # t <anglais> <français>
dire() { notify-send -a TailscaleConnect -i tailscaleconnect TailscaleConnect "$(t "$1" "$2")"; }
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
      systemctl --user stop tailscaleconnect && dire "Remote desktop off. Nobody can connect." "Bureau à distance arrêté. Personne ne peut se connecter."
    elif lancer; then
      dire "Remote desktop on. Allowed devices can ask for access." "Bureau à distance en marche. Les appareils autorisés peuvent demander l'accès."
    else
      dire "Could not start: journalctl --user -u tailscaleconnect" "Impossible de démarrer : journalctl --user -u tailscaleconnect"
    fi ;;
  lien)
    url=$(tailscaleconnect lien --json | jq -r 'select(.pret) | .url // empty')
    [ -n "$url" ] || { dire "No link: is Tailscale connected?" "Pas de lien : Tailscale est-il connecté ?"; exit 1; }
    if [ -n "$WAYLAND_DISPLAY" ]; then printf %s "$url" | wl-copy; else printf %s "$url" | xclip -selection clipboard; fi
    dire "Link copied: $url" "Lien copié : $url" ;;
  couper) if tailscaleconnect couper >/dev/null 2>&1; then dire "Everyone is disconnected." "Toutes les sessions sont coupées."; else dire "TailscaleConnect is not running." "TailscaleConnect ne tourne pas."; fi ;;
  demarrage)      # Cinnamon n'active pas graphical-session.target : l'ouverture de session standard, comprise partout
    a="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/tailscaleconnect.desktop"
    if [ -f "$a" ]; then rm -f "$a" && dire "Will no longer start at login." "Ne se lancera plus à l'ouverture de session."; else
      mkdir -p "$(dirname "$a")" && printf '[Desktop Entry]\nType=Application\nName=TailscaleConnect\nExec=/usr/share/tailscaleconnect/menu.sh lancer\n' > "$a" &&
        dire "Will start at every login." "Se lancera à chaque ouverture de session."
    fi ;;
  reglages) [ -f "$REGLAGES" ] || { dire "Start TailscaleConnect once to create the settings." "Lance TailscaleConnect une fois pour créer les réglages."; exit 1; }; xdg-open "$REGLAGES" ;;
esac
