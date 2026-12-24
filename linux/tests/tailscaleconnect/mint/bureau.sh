#!/usr/bin/env bash
# Dans le conteneur : serveur X virtuel, clavier AZERTY, bureau Cinnamon, éditeur xed. Reste en marche.
set -u
. /src/linux/tests/tailscaleconnect/mint/env.sh
mkdir -p "$HOME/.config/tailscaleconnect"; mkdir -m700 -p "$XDG_RUNTIME_DIR"
Xvfb "$DISPLAY" -nolisten local -screen 0 1280x800x24 +extension RANDR +extension DAMAGE +extension XTEST > /out/x.log 2>&1 &
for _ in $(seq 50); do xdpyinfo >/dev/null 2>&1 && break; sleep 0.1; done
eval "$(dbus-launch --sh-syntax)"
echo "export DBUS_SESSION_BUS_ADDRESS='$DBUS_SESSION_BUS_ADDRESS'" > /tmp/bus
gsettings set org.gnome.libgnomekbd.keyboard layouts "['fr']"
cinnamon-session --session cinnamon2d > /out/cinnamon.log 2>&1 &
for _ in $(seq 60); do xdotool search --class nemo-desktop >/dev/null 2>&1 && break; pgrep -x cinnamon >/dev/null && sleep 0.3 && [ "$SECONDS" -gt 9 ] && break; sleep 0.3; done
xed > /out/xed.log 2>&1 &
for _ in $(seq 60); do xdotool search --onlyvisible --class xed >/dev/null 2>&1 && break; sleep 0.25; done
setxkbmap -query | grep -q 'layout: *fr' || setxkbmap -layout fr
touch /tmp/pret
wait
