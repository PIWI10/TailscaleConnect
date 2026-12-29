#!/usr/bin/env bash
# TailscaleConnect — banc du mode sans Tailscale Inc. : un tailnet jetable géré par Headscale, dans Docker.
#
#   linux/tests/tailscaleconnect/headscale/banc_headscale.sh
#
# Quatre conteneurs, chacun avec son réseau : Headscale, le PC (« atelier », binaire de production, sway sans
# affichage), un appareil autorisé (« pixel ») et un autre qui ne l'est pas (« inconnu »). Rien ne touche au
# Tailscale de la machine. Tout est supprimé à la fin (GARDER=1 pour tout laisser en place).
#
#   GPU=/dev/dri/renderD129     ajoute une vraie session vidéo dans Chromium (puce Intel, VA-API)
#   DOMAINE=tc.example.com CERT=chaine.pem CLE=cle.pem   vrai certificat au lieu de l'autorité jetable
set -uo pipefail

ICI=$(cd "$(dirname "$0")" && pwd)
RACINE=$(cd "$ICI/../../../.." && pwd)
BIN=${BINAIRE:-$RACINE/linux/build/tailscaleconnect}
DOMAINE=${DOMAINE:-tc.exemple.test}
IMAGE=tsc-banc-headscale
P=tscb$$          # préfixe unique : deux bancs peuvent tourner ensemble
RESEAU=$P
TMP=$(mktemp -d)
NOM=atelier.$DOMAINE
URL=https://$NOM:7443
bons=0
rates=0

DEBUT=$SECONDS
ok() { if [ "$2" = 0 ]; then echo "  ok    $1"; bons=$((bons + 1)); else echo "  RATÉ  $1"; rates=$((rates + 1)); fi; }
egal() { [ "$2" = "$3" ]; local r=$?; ok "$1 (${2:-rien})" $r; }

nettoyer() {
    [ "${GARDER:-0}" = 1 ] && { echo "Conteneurs gardés ; journal : $TMP"; return; }
    docker rm -f $P-hs $P-atelier $P-pixel $P-inconnu >/dev/null 2>&1
    docker network rm $RESEAU >/dev/null 2>&1
    rm -r "$TMP"
}
trap nettoyer EXIT

[ -x "$BIN" ] || { echo "Binaire absent : $BIN" >&2; exit 2; }
docker image inspect $IMAGE >/dev/null 2>&1 || docker build -q -t $IMAGE "$ICI" || exit 2

# ------------------------------------------------------------- certificat
mkdir -p "$TMP/tls" "$TMP/hs"
# Autorité jetable : signe toujours le HTTPS de Headscale (son relais DERP l'exige), et celui du PC sauf si CERT est donné.
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 2 -subj "/CN=Autorite jetable" \
    -keyout "$TMP/ca.key" -out "$TMP/tls/ca.pem" 2>/dev/null
signer() {   # nom DNS, clé, certificat
    openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj "/CN=banc" -keyout "$2" -out "$TMP/c.csr" 2>/dev/null
    openssl x509 -req -in "$TMP/c.csr" -CA "$TMP/tls/ca.pem" -CAkey "$TMP/ca.key" -days 2 \
        -extfile <(echo "subjectAltName=DNS:$1") -out "$3" 2>/dev/null
}
signer headscale "$TMP/hs/cle.pem" "$TMP/hs/cert.pem"
if [ -n "${CERT:-}" ]; then
    cp "$CERT" "$TMP/tls/chaine.pem"; cp "$CLE" "$TMP/tls/cle.pem"
else
    signer "*.$DOMAINE" "$TMP/tls/cle.pem" "$TMP/tls/chaine.pem"
fi
chmod 755 "$TMP" "$TMP/tls"; chmod 644 "$TMP"/tls/*.pem "$TMP"/hs/*.pem   # clés jetables, lues par des conteneurs

# --------------------------------------------------------------- tailnet
sed "s/@DOMAINE@/$DOMAINE/" "$ICI/headscale.yaml" > "$TMP/hs/config.yaml"
chmod 755 "$TMP/hs"
docker network create $RESEAU >/dev/null || exit 2
docker run -d --name $P-hs --network $RESEAU --network-alias headscale -v "$TMP/hs:/etc/headscale:ro" \
    --tmpfs /var/lib/headscale --tmpfs /var/run/headscale headscale/headscale:0.29.7 serve >/dev/null || exit 2
hs() { docker exec $P-hs headscale "$@"; }
for _ in $(seq 30); do hs users create banc >/dev/null 2>&1 && break; sleep 0.5; done
UTIL=$(hs users list -o json | jq '.[0].id')
CLEF=$(hs preauthkeys create -u "$UTIL" --reusable -e 1h -o json | jq -r .key)

lancer_noeud() {
    local n=$1; shift
    docker run -d --init --name "$P-$n" --hostname "$n" --network $RESEAU --cap-add NET_ADMIN --device /dev/net/tun "$@" \
        -v "$TMP/tls:/tls:ro" -v "$BIN:/opt/tsc/tailscaleconnect:ro" -v "$RACINE/web:/opt/tsc/web:ro" \
        -v "$ICI/..:/banc:ro" $IMAGE sleep infinity >/dev/null
    docker exec "$P-$n" sh -c 'cp /tls/ca.pem /etc/ca-certificates/trust-source/anchors/ && update-ca-trust'
    docker exec -d "$P-$n" tailscaled --state=/root/ts.state
    for _ in $(seq 30); do
        docker exec "$P-$n" test -S /run/tailscale/tailscaled.sock && break; sleep 0.3; done
    docker exec "$P-$n" tailscale up --login-server https://headscale:8443 --auth-key "$CLEF" --hostname "$n" --timeout 30s >/dev/null 2>&1
}
lancer_noeud atelier ${GPU:+--device "$GPU"} &
lancer_noeud pixel --shm-size 512m &
lancer_noeud inconnu &
wait
dans() { local n=$1; shift; docker exec "$P-$n" "$@"; }
pc() { docker exec -u 1000:1000 -e HOME=/home/essai -e XDG_RUNTIME_DIR=/run/essai -e WAYLAND_DISPLAY=wayland-1 "$@"; }
# Le premier contact entre deux machines prend quelques secondes (recherche du chemin direct) : fait ici.
contact() {
    for n in pixel inconnu; do (for _ in 1 2 3 4 5 6; do dans $n timeout 5 tailscale ping -c 2 atelier >/dev/null 2>&1 && break; done) & done
    wait
}
contact
IP_PC=$(dans atelier tailscale ip -4); IP_PIXEL=$(dans pixel tailscale ip -4)

echo "Headscale $(hs version | awk '/version/{print $3; exit}') · tailscale $(dans atelier tailscale version | head -1) · $NOM"
dans atelier timeout 10 tailscale cert "$NOM" >/dev/null 2>&1; r=$?; [ $r -ne 0 ]; ok "tailscale cert est refusé par Headscale (d'où ce mode)" $?

# ------------------------------------------------------------------ hôte
dans atelier sh -c 'mkdir -p /home/essai/.config/tailscaleconnect /home/essai/tls /run/essai &&
    cp /tls/chaine.pem /tls/cle.pem /home/essai/tls/ && chmod 600 /home/essai/tls/cle.pem &&
    chown -R 1000:1000 /home/essai /run/essai && chmod 700 /run/essai'
echo '{"appareils":{"pixel":{"controle":true}},"accord_sur_le_pc":true,
 "certificat":{"fichier":"~/tls/chaine.pem","cle":"~/tls/cle.pem"}}' |
    pc -i $P-atelier sh -c 'cat > ~/.config/tailscaleconnect/garde.json'
pc -d -e WLR_BACKENDS=headless -e WLR_RENDERER=pixman -e WLR_LIBINPUT_NO_DEVICES=1 $P-atelier \
    sh -c 'exec sway -c /dev/null > /tmp/sway.log 2>&1'
sleep 2
pc -d $P-atelier sh -c 'exec /opt/tsc/tailscaleconnect up > /tmp/hote.log 2>&1'
for _ in $(seq 40); do dans atelier grep -q "built-in HTTPS" /tmp/hote.log 2>/dev/null && break; sleep 0.25; done
dans atelier grep -q "built-in HTTPS: $URL" /tmp/hote.log; ok "l'hôte publie $URL sans tailscale serve" $?
egal "le lien affiché est celui-là" "$(pc $P-atelier /opt/tsc/tailscaleconnect lien)" "$URL"
ecoute=$(dans atelier ss -Hltn 'sport = :7443' | awk '{print $4}' | sort | tr '\n' ' ')
case "$ecoute" in *0.0.0.0*|*"*:"*|"") false ;; *"$IP_PC"*) true ;; *) false ;; esac; ok "écoute seulement sur le tailnet ($ecoute)" $?

code() { local n=$1; shift; dans "$n" curl -s -o /dev/null -w '%{http_code}' --max-time "${DELAI:-8}" "$@" 2>/dev/null; }
journal() { dans atelier grep -c "\"evenement\":\"$1\".*\"appareil\":\"$2\"" /home/essai/.local/state/tailscaleconnect/journal.jsonl 2>/dev/null; }

# ---------------------------------------------------------------- refus
egal "appareil hors liste : refusé" "$(code inconnu $URL/)" 403
[ "$(journal refuse_inconnu inconnu)" -ge 1 ]; ok "… et journalisé sous son vrai nom" $?
egal "hors liste, X-Forwarded-For de pixel : refusé" "$(code inconnu -H "X-Forwarded-For: $IP_PIXEL" $URL/)" 403
egal "hors liste, se dit local (Host 127.0.0.1) : refusé" \
    "$(code inconnu -H 'Host: 127.0.0.1:7442' -H 'X-TailRemote-Local: x' $URL/api/tailscaleconnect/etat)" 403
IP_DOCKER=$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' $P-atelier)
egal "hors du tailnet, par l'adresse Docker : rien n'écoute" "$(code pixel -k --resolve "$NOM:7443:$IP_DOCKER" $URL/)" 000
docker run --rm --network $RESEAU --cap-add NET_ADMIN $IMAGE sh -c \
    "ip route add $IP_PC via $IP_DOCKER && curl -sk --max-time 4 -o /dev/null https://$IP_PC:7443/" >/dev/null 2>&1
[ $? -ne 0 ]; ok "paquets envoyés à l'adresse du tailnet par une autre interface : sans réponse" $?
egal "un programme du PC qui imite le relais : refusé" \
    "$(pc $P-atelier curl -s -o /dev/null -w '%{http_code}' -H "Host: $NOM:7443" -H "X-Forwarded-For: $IP_PIXEL" http://127.0.0.1:7442/)" 403

# ---------------------------------------------------------------- accord
( DELAI=40 code pixel $URL/ > "$TMP/pixel" ) &
attente=$!
for _ in $(seq 40); do pc $P-atelier /opt/tsc/tailscaleconnect garde 2>/dev/null | grep -q "pixel.*waiting" && break; sleep 0.25; done
pc $P-atelier /opt/tsc/tailscaleconnect garde | grep -q "pixel.*waiting"; ok "appareil autorisé : la page attend l'accord du PC" $?
pc $P-atelier /opt/tsc/tailscaleconnect accepter pixel >/dev/null; ok "accepter pixel" $?
wait $attente
egal "la page s'ouvre après l'accord, certificat vérifié" "$(cat "$TMP/pixel")" 200
egal "Origin étranger sur une action : refusé" "$(code pixel -X POST -H 'Origin: https://ailleurs.test' $URL/api/offer)" 403

# ----------------------------------------------------------------- vidéo
if [ -n "${GPU:-}" ]; then
    pc -d $P-atelier sh -c 'exec mpv --no-config --vo=wlshm --fs --loop --no-audio "av://lavfi:testsrc2=s=1280x720:r=30" > /tmp/mpv.log 2>&1'
    dans pixel env LARG=1280 HAUT=720 SANS_BAC=1 timeout 60 python3 -I /banc/mesure_flux.py "$URL" 6 /tmp/flux.json > "$TMP/flux" 2>&1
    echo "        $(tail -1 "$TMP/flux")"
    jq -e '.images_par_s > 10' <(tail -1 "$TMP/flux") >/dev/null 2>&1; ok "session vidéo WebRTC réelle dans Chromium" $?
    [ "$(journal session_ouverte pixel)" -ge 1 ]; ok "session journalisée au nom de pixel" $?
fi

# ------------------------------------------- tailscaled relancé, coupure
dans atelier pkill tailscaled 2>/dev/null; sleep 1
docker exec -d $P-atelier tailscaled --state=/root/ts.state
sleep 1; contact
for _ in $(seq 15); do [ "$(DELAI=2 code pixel $URL/)" = 200 ] && break; sleep 0.5; done
egal "tailscaled relancé : l'écoute revient toute seule" "$(code pixel $URL/)" 200
pc $P-atelier /opt/tsc/tailscaleconnect couper >/dev/null
egal "après « couper » : refusé" "$(code pixel $URL/)" 403

# --------------------------------------------------------- nom usurpé
ID_PIXEL=$(hs nodes list -o json | jq '.[] | select(.given_name=="pixel") | .id'); ID_INCONNU=$(hs nodes list -o json | jq '.[] | select(.given_name=="inconnu") | .id')
hs nodes rename -i "$ID_PIXEL" ancien >/dev/null 2>&1; hs nodes rename -i "$ID_INCONNU" pixel >/dev/null 2>&1
for _ in $(seq 20); do dans atelier tailscale whois --json "$(dans inconnu tailscale ip -4)" | jq -r .Node.Name | grep -q '^pixel\.' && break; sleep 0.5; done
sleep 1
for _ in $(seq 20); do DELAI=2 code inconnu $URL/ >/dev/null; [ "$(journal empreinte_differente pixel)" -ge 1 ] && break; sleep 2; done
egal "un autre appareil prend le nom « pixel » : refusé" "$(code inconnu $URL/)" 403
[ "$(journal empreinte_differente pixel)" -ge 1 ]; ok "… parce que son identifiant diffère" $?

# ----------------------------------------------------------------- arrêt
pc $P-atelier pkill -INT -x tailscaleconnec; sleep 3
egal "hôte arrêté : le port se ferme" "$(dans atelier ss -Hltn 'sport = :7443')" ""

[ $rates = 0 ] || { echo "--- hôte"; dans atelier tail -15 /tmp/hote.log; dans atelier tail -15 /home/essai/.local/state/tailscaleconnect/journal.jsonl; }
echo
echo "$bons réussis, $rates ratés en $((SECONDS - DEBUT)) s"
[ $rates = 0 ]
