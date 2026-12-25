#!/usr/bin/env bash
# TailscaleConnect — banc d'essai de la garde, sans navigateur et sans rien afficher à l'écran.
#
#   linux/tests/tailscaleconnect/banc_garde.sh
#
# Construit tailscaleconnect-banc (linux/build-banc), le lance sur 127.0.0.1:17442 avec des réglages
# jetables, imite trois visiteurs Tailscale par des relais locaux, puis vérifie :
# refus d'un appareil absent de la liste, attente puis accord, refus de deux minutes,
# droits « regarder seulement », routes réservées au PC, coupure générale, journal.
# À relancer après chaque reprise des nouveautés de TailRemote.
set -euo pipefail

ICI=$(cd "$(dirname "$0")" && pwd)
RACINE=$(cd "$ICI/../../.." && pwd)
PORT=17442
TMP=$(mktemp -d)
PIDS=()
nettoyer() {
    for p in "${PIDS[@]}"; do kill "$p" 2>/dev/null || true; done
    rm -rf "$TMP"
}
trap nettoyer EXIT

reussis=0; rates=0
verifie() {   # verifie <libellé> <attendu> <obtenu>
    if [[ "$3" == *"$2"* ]]; then reussis=$((reussis + 1)); printf '  ok    %s\n' "$1"
    else rates=$((rates + 1)); printf '  RATÉ  %s\n        attendu : %s\n        obtenu  : %s\n' "$1" "$2" "$3"; fi
}

if ss -ltn | grep -q "127.0.0.1:$PORT "; then echo "Le port $PORT est déjà pris." >&2; exit 1; fi

cmake -S "$RACINE/linux" -B "$RACINE/linux/build-banc" -G Ninja -DCMAKE_BUILD_TYPE=Release -DTSCONNECT_BANC_ESSAI=ON >/dev/null
cmake --build "$RACINE/linux/build-banc" >/dev/null
BANC="$RACINE/linux/build-banc/tailscaleconnect-banc"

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
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.11 18601 "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.9  18602 "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.10 18603 "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.12 18604 "$PORT" & PIDS+=($!)
python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.13 18605 "$PORT" & PIDS+=($!)
for n in 14 15 16 17; do python3 -I "$ICI/faux_serve.py" "$AUTORITE" 100.64.0.$n $((18592 + n)) "$PORT" & PIDS+=($!); done
for _ in $(seq 50); do ss -ltn | grep -q "127.0.0.1:$PORT " && ss -ltn | grep -q "127.0.0.1:18605 " && ss -ltn | grep -q "127.0.0.1:18609 " && break; sleep 0.2; done

code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
corps() { curl -s "$@"; }

echo "Appareil absent de la liste"
verifie "page refusée" 403 "$(code http://127.0.0.1:18601/)"
verifie "API refusée" "pas autorisé" "$(corps http://127.0.0.1:18601/api/status)"
verifie "même le code de la page" 403 "$(code http://127.0.0.1:18601/app.js)"

echo "Routes réservées au PC"
verifie "couper depuis le tailnet" 403 "$(code -X POST http://127.0.0.1:18602/api/tailscaleconnect/couper)"

echo "Attente puis accord"
( code -m 70 http://127.0.0.1:18602/ > "$TMP/attente" ) &
sleep 1.5
verifie "demande visible" "en_attente" "$("$BANC" garde --port "$PORT")"
verifie "accepter" "accès accordé" "$("$BANC" accepter telephone-test --port "$PORT")"
wait $!
verifie "la page s'ouvre après l'accord" 200 "$(cat "$TMP/attente")"
verifie "l'accord vaut pour l'API" 200 "$(code http://127.0.0.1:18602/api/status)"

echo "« Regarder » répond aussi à la requête qui attendait"
"$BANC" couper --port "$PORT" >/dev/null; sleep 0.3
python3 -I - "$TMP/cfg/tailscaleconnect/garde.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d["appareils"]["montre-test"] = {"controle": True}; open(sys.argv[1], "w").write(json.dumps(d, indent=2))
PY
sleep 1.2
( code -m 70 -X POST -H 'Content-Type: application/json' --data '{"text":"pirate"}' http://127.0.0.1:18605/api/clipboard > "$TMP/ecrit" ) &
sleep 1.5
verifie "accepter pour regarder" "regarder seulement" "$("$BANC" accepter montre-test --regarder --port "$PORT")"
wait $!
verifie "l'écriture en attente est refusée" 403 "$(cat "$TMP/ecrit")"
verifie "la lecture est permise" 200 "$(code http://127.0.0.1:18605/api/status)"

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
verifie "appareil de confiance : la page s'ouvre sans rien demander" 200 "$(code -m 5 http://127.0.0.1:18607/)"
verifie "un autre sous son nom : refusé" "ce n'est pas lui" "$(corps -m 5 http://127.0.0.1:18609/api/status)"
( code -m 70 http://127.0.0.1:18606/ > "$TMP/horloge" ) & A=$!
( code -m 70 http://127.0.0.1:18608/ > "$TMP/cadran" ) & C=$!
sleep 1.5
verifie "« toujours » pendant la demande" "ne demandera plus" "$("$BANC" toujours horloge-test)"
verifie "« accepter --toujours »" "ne demandera plus" "$("$BANC" accepter cadran-test --toujours --port "$PORT")"
wait $A $C
verifie "les deux pages s'ouvrent" "200 200" "$(cat "$TMP/horloge") $(cat "$TMP/cadran")"
verifie "identifiant écrit, droits gardés" "False id-horloge True" "$(python3 -I -c 'import json,sys; a=json.load(open(sys.argv[1]))["appareils"]["horloge-test"]; print(a["controle"], a["id"], a["sans_demander"])' "$G")"
verifie "regarder seulement reste vrai" 403 "$(code http://127.0.0.1:18606/api/clipboard)"
verifie "« demander » le retire" "None" "$("$BANC" demander horloge-test >/dev/null; python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["appareils"]["horloge-test"].get("sans_demander"))' "$G")"
verifie "pas pour le réseau local" "réseau local" "$("$BANC" toujours lan-192-0-2-7 2>&1 || true)"
verifie "pas pour un appareil hors liste" "pas sur la liste" "$("$BANC" toujours nas-test 2>&1 || true)"
verifie "pas avec une durée" "ne va pas" "$("$BANC" accepter cadran-test --toujours --duree 15 2>&1 || true)"

sed -i 's/"accord_sur_le_pc": true/"accord_sur_le_pc": false/' "$G"
"$BANC" demander horloge-test >/dev/null
verifie "partant d'un PC qui ne demande à personne : lui seul redemande" "True None True True" "$(python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); a=d["appareils"]; print(d["accord_sur_le_pc"], a["horloge-test"].get("sans_demander"), a["cadran-test"]["sans_demander"], a["telephone-test"]["sans_demander"])' "$G")"
"$BANC" demander telephone-test >/dev/null

echo "Nom volé (même nom, autre identifiant Tailscale)"
verifie "empreinte notée au premier contact" "id-tel" "$(cat "$TMP/state/tailscaleconnect/empreintes.json")"
verifie "imposteur refusé" "ce n'est pas lui" "$(corps http://127.0.0.1:18604/api/status)"

echo "Refus"
( corps -m 70 http://127.0.0.1:18603/api/status > "$TMP/refus" ) &
sleep 1.5
"$BANC" refuser tablette-test --port "$PORT" >/dev/null
wait $!
verifie "refusé sur le PC" "Accès refusé" "$(cat "$TMP/refus")"
verifie "pas de nouvelle demande pendant 2 min" "deux minutes" "$(corps http://127.0.0.1:18603/api/status)"

echo "Regarder seulement (réglage relu à chaud)"
sed -i 's/"accord_sur_le_pc": true/"accord_sur_le_pc": false/' "$TMP/cfg/tailscaleconnect/garde.json"
python3 -I - "$TMP/cfg/tailscaleconnect/garde.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1])); d["appareils"]["montre-test"] = {"controle": False}; open(sys.argv[1], "w").write(json.dumps(d, indent=2))
PY
sleep 1.2
verifie "un refus tient même sans accord demandé" "deux minutes" "$(corps http://127.0.0.1:18603/api/status)"
verifie "statut lisible" 200 "$(code http://127.0.0.1:18605/api/status)"
verifie "presse-papiers (lecture)" 403 "$(code http://127.0.0.1:18605/api/clipboard)"
verifie "presse-papiers (écriture)" 403 "$(code -X POST -H 'Content-Type: application/json' --data '{}' http://127.0.0.1:18605/api/clipboard)"
verifie "envoi de fichier" 403 "$(code -X POST --data x http://127.0.0.1:18605/api/files/upload)"
verifie "sonde de dépôt (bouge le curseur)" 403 "$(code 'http://127.0.0.1:18605/api/drop-target?x=0.5&y=0.5')"
verifie "écrans virtuels" 403 "$(code -X POST -H 'Content-Type: application/json' --data '{}' http://127.0.0.1:18605/api/displays)"
sed -i 's/"accord_sur_le_pc": false/"accord_sur_le_pc": true/' "$TMP/cfg/tailscaleconnect/garde.json"
sleep 1.2

echo "Coupure générale"
verifie "couper" "Tout est coupé" "$("$BANC" couper --port "$PORT")"
verifie "accord retiré après coupure" 403 "$(code http://127.0.0.1:18602/api/status)"
verifie "même un appareil toujours accepté est bloqué" "deux minutes" "$(corps http://127.0.0.1:18607/api/status)"

echo "Journal"
J="$TMP/state/tailscaleconnect/journal.jsonl"
for ev in demarrage refuse_inconnu empreinte_enregistree empreinte_differente accord_demande accorde appareil_confiance refuse coupure; do
    verifie "événement $ev" "\"evenement\":\"$ev\"" "$(grep "\"evenement\":\"$ev\"" "$J" | head -1)"
done

echo
echo "$reussis réussis, $rates ratés"
[ "$rates" -eq 0 ]
