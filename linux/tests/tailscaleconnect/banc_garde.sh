#!/usr/bin/env bash
# TailscaleConnect — banc d'essai de la garde, sans navigateur et sans rien afficher à l'écran.
#
#   linux/tests/tailscaleconnect/banc_garde.sh          en anglais, la langue par défaut
#   BANC_LANGUE=fr linux/tests/…/banc_garde.sh          les mêmes vérifications, l'appli en français
#   BANC_PROGRAMME=…/tailscaleconnect-banc              programme déjà construit ; BANC_DECALAGE=100 : autres ports
#
# Construit tailscaleconnect-banc (linux/build-banc), le lance sur 127.0.0.1:17442 avec des réglages
# jetables, imite trois visiteurs Tailscale par des relais locaux, puis vérifie :
# refus d'un appareil absent de la liste, attente puis accord, refus de deux minutes,
# droits « regarder seulement », routes réservées au PC, coupure générale, journal.
# À relancer après chaque reprise des nouveautés de TailRemote.
set -euo pipefail

ICI=$(cd "$(dirname "$0")" && pwd)
RACINE=$(cd "$ICI/../../.." && pwd)
D=${BANC_DECALAGE:-0}      # d'autres ports, pour deux bancs en même temps
PORT=$((17442 + D))
TMP=$(mktemp -d)
PIDS=()
nettoyer() {
    for p in "${PIDS[@]}"; do kill "$p" 2>/dev/null || true; done
    rm -rf "$TMP"
}
trap nettoyer EXIT

export TSCONNECT_LANGUE="${BANC_LANGUE:-en}"
t() { if [ "$TSCONNECT_LANGUE" = fr ]; then printf %s "$2"; else printf %s "$1"; fi; }      # t <anglais> <français>

reussis=0; rates=0
verifie() {   # verifie <libellé> <attendu> <obtenu>
    if [[ "$3" == *"$2"* ]]; then reussis=$((reussis + 1)); printf '  ok    %s\n' "$1"
    else rates=$((rates + 1)); printf '  RATÉ  %s\n        attendu : %s\n        obtenu  : %s\n' "$1" "$2" "$3"; fi
}

if ss -ltn | grep -q "127.0.0.1:$PORT "; then echo "Le port $PORT est déjà pris." >&2; exit 1; fi

BANC=${BANC_PROGRAMME:-}
if [ -z "$BANC" ]; then
    cmake -S "$RACINE/linux" -B "$RACINE/linux/build-banc" -G Ninja -DCMAKE_BUILD_TYPE=Release -DTSCONNECT_BANC_ESSAI=ON >/dev/null
    cmake --build "$RACINE/linux/build-banc" >/dev/null
    BANC="$RACINE/linux/build-banc/tailscaleconnect-banc"
fi

AUTORITE=$(tailscale status --json | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["Self"]["DNSName"].rstrip("."))'):7443

mkdir -p "$TMP/cfg/tailscaleconnect" "$TMP/state"
cat > "$TMP/cfg/tailscaleconnect/garde.json" <<'EOF'
{
  "appareils": {
    "telephone-test": { "controle": true },
    "tablette-test": { "controle": false }
  },
  "accord_sur_le_pc": true,
  "duree_accord_min": 240,
  "reseau_local": false,
  "verifier_maj": false
}
EOF
export XDG_CONFIG_HOME="$TMP/cfg" XDG_STATE_HOME="$TMP/state" TSCONNECT_BANC_SILENCE=1
export TSCONNECT_BANC_WHOIS="100.64.0.9=telephone-test/id-tel,100.64.0.10=tablette-test/id-tab,100.64.0.11=nas-test/id-nas,100.64.0.12=telephone-test/id-imposteur,100.64.0.13=montre-test/id-montre,100.64.0.14=horloge-test/id-horloge,100.64.0.15=reveil-test/id-reveil,100.64.0.16=cadran-test/id-cadran,100.64.0.17=reveil-test/id-faux-reveil"

"$BANC" up --no-serve --port "$PORT" --web-dir "$RACINE/web" > "$TMP/hote.log" 2>&1 &
PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.11 $((18601 + D)) "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.9  $((18602 + D)) "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.10 $((18603 + D)) "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.12 $((18604 + D)) "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.13 $((18605 + D)) "$PORT" & PIDS+=($!)
for n in 14 15 16 17; do python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.$n $((18592 + n + D)) "$PORT" & PIDS+=($!); done
for _ in $(seq 50); do ss -ltn | grep -q "127.0.0.1:$PORT " && ss -ltn | grep -q "127.0.0.1:$((18605 + D)) " && ss -ltn | grep -q "127.0.0.1:$((18609 + D)) " && break; sleep 0.2; done

code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
corps() { curl -s "$@"; }

echo "Appareil absent de la liste"
verifie "page refusée" 403 "$(code http://127.0.0.1:$((18601 + D))/)"
verifie "page dans la langue du PC" "<html lang=\"$TSCONNECT_LANGUE\">" "$(corps http://127.0.0.1:$((18601 + D))/)"
verifie "API refusée" "$(t "not allowed" "pas autorisé")" "$(corps http://127.0.0.1:$((18601 + D))/api/status)"
verifie "même le code de la page" 403 "$(code http://127.0.0.1:$((18601 + D))/app.js)"

echo "Routes réservées au PC"
verifie "couper depuis le tailnet" 403 "$(code -X POST http://127.0.0.1:$((18602 + D))/api/tailscaleconnect/couper)"

echo "Attente puis accord"
( code -m 70 http://127.0.0.1:$((18602 + D))/ > "$TMP/attente" ) &
sleep 1.5
verifie "demande visible" "$(t "waiting for your answer" "attend ta réponse")" "$("$BANC" garde --port "$PORT")"
verifie "état lu par le widget : jamais traduit" "en_attente" "$("$BANC" guard --json --port "$PORT")"
verifie "accepter" "$(t "access granted" "accès accordé")" "$("$BANC" accept telephone-test --port "$PORT")"
wait $!
verifie "la page s'ouvre après l'accord" 200 "$(cat "$TMP/attente")"
verifie "l'accord vaut pour l'API" 200 "$(code http://127.0.0.1:$((18602 + D))/api/status)"

echo "« Regarder » répond aussi à la requête qui attendait"
"$BANC" couper --port "$PORT" >/dev/null; sleep 0.3
python3 -I - "$TMP/cfg/tailscaleconnect/garde.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d["appareils"]["montre-test"] = {"controle": True}; open(sys.argv[1], "w").write(json.dumps(d, indent=2))
PY
sleep 1.2
( code -m 70 -X POST -H 'Content-Type: application/json' --data '{"text":"pirate"}' http://127.0.0.1:$((18605 + D))/api/clipboard > "$TMP/ecrit" ) &
sleep 1.5
verifie "accepter pour regarder" "$(t "to watch only" "regarder seulement")" "$("$BANC" accepter montre-test --regarder --port "$PORT")"
wait $!
verifie "l'écriture en attente est refusée" 403 "$(cat "$TMP/ecrit")"
verifie "la lecture est permise" 200 "$(code http://127.0.0.1:$((18605 + D))/api/status)"

echo "Toujours accepter"
G="$TMP/cfg/tailscaleconnect/garde.json"
python3 -I - "$G" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); a = d["appareils"]
a["horloge-test"] = {"controle": False}; a["cadran-test"] = {"controle": True}
a["reveil-test"] = {"controle": True, "id": "id-reveil", "sans_demander": True}
open(sys.argv[1], "w").write(json.dumps(d, indent=2))
PY
sleep 1.2
verifie "appareil de confiance : la page s'ouvre sans rien demander" 200 "$(code -m 5 http://127.0.0.1:$((18607 + D))/)"
verifie "un autre sous son nom : refusé" "$(t "it is not that device" "ce n'est pas lui")" "$(corps -m 5 http://127.0.0.1:$((18609 + D))/api/status)"
( code -m 70 http://127.0.0.1:$((18606 + D))/ > "$TMP/horloge" ) & A=$!
( code -m 70 http://127.0.0.1:$((18608 + D))/ > "$TMP/cadran" ) & C=$!
sleep 1.5
verifie "« toujours » pendant la demande" "$(t "will not ask again" "ne demandera plus")" "$("$BANC" always horloge-test)"
verifie "« accepter --toujours »" "$(t "will not ask again" "ne demandera plus")" "$("$BANC" accepter cadran-test --toujours --port "$PORT")"
wait $A $C
verifie "les deux pages s'ouvrent" "200 200" "$(cat "$TMP/horloge") $(cat "$TMP/cadran")"
verifie "identifiant écrit, droits gardés" "False id-horloge True" "$(python3 -I -c 'import json,sys; a=json.load(open(sys.argv[1]))["appareils"]["horloge-test"]; print(a["controle"], a["id"], a["sans_demander"])' "$G")"
verifie "regarder seulement reste vrai" 403 "$(code http://127.0.0.1:$((18606 + D))/api/clipboard)"
verifie "« demander » le retire" "None" "$("$BANC" demander horloge-test >/dev/null; python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["appareils"]["horloge-test"].get("sans_demander"))' "$G")"
verifie "pas pour le réseau local" "$(t "local network" "réseau local")" "$("$BANC" toujours lan-192-0-2-7 2>&1 || true)"
verifie "pas pour un appareil hors liste" "$(t "not on the list" "pas sur la liste")" "$("$BANC" toujours nas-test 2>&1 || true)"
verifie "pas avec une durée" "$(t "cannot be combined" "ne va pas")" "$("$BANC" accept cadran-test --always --minutes 15 2>&1 || true)"

sed -i 's/"accord_sur_le_pc": true/"accord_sur_le_pc": false/' "$G"
"$BANC" demander horloge-test >/dev/null
verifie "partant d'un PC qui ne demande à personne : lui seul redemande" "True None True True" "$(python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); a=d["appareils"]; print(d["accord_sur_le_pc"], a["horloge-test"].get("sans_demander"), a["cadran-test"]["sans_demander"], a["telephone-test"]["sans_demander"])' "$G")"
"$BANC" demander telephone-test >/dev/null

echo "Nom volé (même nom, autre identifiant Tailscale)"
verifie "empreinte notée au premier contact" "id-tel" "$(cat "$TMP/state/tailscaleconnect/empreintes.json")"
verifie "imposteur refusé" "$(t "it is not that device" "ce n'est pas lui")" "$(corps http://127.0.0.1:$((18604 + D))/api/status)"

echo "Refus"
( corps -m 70 http://127.0.0.1:$((18603 + D))/api/status > "$TMP/refus" ) &
sleep 1.5
"$BANC" refuser tablette-test --port "$PORT" >/dev/null
wait $!
verifie "refusé sur le PC" "$(t "Refused on the computer" "Accès refusé")" "$(cat "$TMP/refus")"
verifie "pas de nouvelle demande pendant 2 min" "$(t "two minutes" "deux minutes")" "$(corps http://127.0.0.1:$((18603 + D))/api/status)"

echo "Regarder seulement (réglage relu à chaud)"
sed -i 's/"accord_sur_le_pc": true/"accord_sur_le_pc": false/' "$TMP/cfg/tailscaleconnect/garde.json"
python3 -I - "$TMP/cfg/tailscaleconnect/garde.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d["appareils"]["montre-test"] = {"controle": False}; open(sys.argv[1], "w").write(json.dumps(d, indent=2))
PY
sleep 1.2
verifie "un refus tient même sans accord demandé" "$(t "two minutes" "deux minutes")" "$(corps http://127.0.0.1:$((18603 + D))/api/status)"
verifie "statut lisible" 200 "$(code http://127.0.0.1:$((18605 + D))/api/status)"
verifie "presse-papiers (lecture)" 403 "$(code http://127.0.0.1:$((18605 + D))/api/clipboard)"
verifie "presse-papiers (écriture)" 403 "$(code -X POST -H 'Content-Type: application/json' --data '{}' http://127.0.0.1:$((18605 + D))/api/clipboard)"
verifie "envoi de fichier" 403 "$(code -X POST --data x http://127.0.0.1:$((18605 + D))/api/files/upload)"
verifie "sonde de dépôt (bouge le curseur)" 403 "$(code "http://127.0.0.1:$((18605 + D))/api/drop-target?x=0.5&y=0.5")"
verifie "écrans virtuels" 403 "$(code -X POST -H 'Content-Type: application/json' --data '{}' http://127.0.0.1:$((18605 + D))/api/displays)"
sed -i 's/"accord_sur_le_pc": false/"accord_sur_le_pc": true/' "$TMP/cfg/tailscaleconnect/garde.json"
sleep 1.2

echo "Coupure générale"
verifie "couper" "$(t "Everyone is disconnected" "Tout est coupé")" "$("$BANC" disconnect --port "$PORT")"
verifie "accord retiré après coupure" 403 "$(code http://127.0.0.1:$((18602 + D))/api/status)"
verifie "même un appareil toujours accepté est bloqué" "$(t "two minutes" "deux minutes")" "$(corps http://127.0.0.1:$((18607 + D))/api/status)"

echo "Journal"
J="$TMP/state/tailscaleconnect/journal.jsonl"
for ev in demarrage refuse_inconnu empreinte_enregistree empreinte_differente accord_demande accorde appareil_confiance refuse coupure; do
    verifie "événement $ev" "\"evenement\":\"$ev\"" "$(grep "\"evenement\":\"$ev\"" "$J" | head -1)"
done
verifie "historique dans la langue choisie" "$(t "everyone disconnected" "tout coupé")" "$("$BANC" history)"
verifie "liste dans la langue choisie" "$(t "watch only" "regarder seulement")" "$("$BANC" devices)"
if [ "$TSCONNECT_LANGUE" = en ]; then      # une commande par ligne : aucun mot français ne doit rester à l'écran
    verifie "aucun accent dans ce que montrent les commandes" "0" "$( { "$BANC" guard --port "$PORT"; "$BANC" history 200; "$BANC" devices; "$BANC" --help; } | grep -c '[éèêàçùôî«»]' || true)"
fi

echo
echo "$reussis réussis, $rates ratés"
[ "$rates" -eq 0 ]
