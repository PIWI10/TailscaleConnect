#!/usr/bin/env bash
# Dans le conteneur : bus, PipeWire et bureau sans écran (1280x800, clavier français), puis un éditeur de texte ouvert sur /tmp/texte.txt.
. /src/linux/tests/tailscaleconnect/wayland/env.sh
mkdir -p "$HOME/.config/tailscaleconnect"; mkdir -m700 -p "$XDG_RUNTIME_DIR"
dbus-daemon --session --address="$DBUS_SESSION_BUS_ADDRESS" --nofork --nopidfile > /out/bus.log 2>&1 &
sleep 0.5
pipewire > /out/pipewire.log 2>&1 & sleep 0.3; wireplumber > /out/wireplumber.log 2>&1 &
: > /tmp/texte.txt; : > /out/hote.log
if [ "$BUREAU" = gnome ]; then
    gsettings set org.gnome.desktop.input-sources sources "[('xkb', 'fr')]"
    gsettings set org.gnome.desktop.session idle-delay 0
    gsettings set org.gnome.shell welcome-dialog-last-shown-version 999
    gnome-shell --headless --wayland --unsafe-mode --virtual-monitor 1280x800 --wayland-display wayland-0 > /out/bureau.log 2>&1 &
else
    printf '[Layout]\nLayoutList=fr\nUse=true\n' > "$HOME/.config/kxkbrc"
    export KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
    # Personne ne peut cliquer « Partager » ici : l'accord que KDE retient est posé d'avance (« flatpak permission-set kde-authorized … »).
    gdbus call --session -d org.freedesktop.impl.portal.PermissionStore -o /org/freedesktop/impl/portal/PermissionStore \
        -m org.freedesktop.impl.portal.PermissionStore.SetPermission kde-authorized true remote-desktop '' "['yes']" > /out/permission.log 2>&1
    kwin_wayland --virtual --width 1280 --height 800 --socket wayland-0 > /out/bureau.log 2>&1 &
fi
for _ in $(seq 80); do [ -S "$XDG_RUNTIME_DIR/wayland-0" ] && break; sleep 0.25; done; sleep 4
dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE HOME LIBGL_ALWAYS_SOFTWARE KDE_FULL_SESSION KDE_SESSION_VERSION 2>/dev/null
if [ "$BUREAU" = gnome ]; then gnome-text-editor --new-window /tmp/texte.txt > /out/editeur.log 2>&1 &
else kwrite /tmp/texte.txt > /out/editeur.log 2>&1 & fi
sleep 3; touch /tmp/pret; wait
