#!/usr/bin/env python3
"""TailscaleConnect : donne aux hôtes Windows et macOS leur propre nom, à la place de TailRemote.

    scripts/tailscaleconnect-nom.py            change les fichiers
    scripts/tailscaleconnect-nom.py --verifier  échoue s'il reste quelque chose à changer

Rejouable : à relancer après chaque reprise de TailRemote. Ne touche ni aux commentaires, ni aux noms du code (classes, modules,
variables TAILREMOTE_…), ni à ce que les hôtes et la page se disent entre eux (en-tête X-TailRemote-Local, « service »: « tailremote »,
_tailremote._tcp), ni aux adresses tailremote.com, ni aux crédits de l'auteur."""
import re
import subprocess
import sys
from pathlib import Path

RACINE = Path(__file__).resolve().parent.parent
DOSSIERS = ['windows', 'macos', 'tests/windows', 'tests/macos', 'tests/gui', '.github/workflows/build-windows.yml']
EXCLUS = {'macos/Package.swift', 'macos/Package.resolved'}
CODE = {'.cpp', '.h', '.c', '.swift'}
TEXTE = {'.ps1', '.sh', '.plist', '.in', '.txt', '.rc', '.manifest', '.py', '.yml'}
RENOMMES = {
    'windows/Packaging/TailRemote.ico': 'windows/Packaging/TailscaleConnect.ico',
    'macos/Packaging/TailRemote.icns': 'macos/Packaging/TailscaleConnect.icns',
    'macos/Packaging/com.reddawn.tailremote.daemon.plist': 'macos/Packaging/io.github.piwi10.tailscaleconnect.daemon.plist',
}
# Aide et confidentialité : les pages de TailscaleConnect, pas celles d'une autre appli.
DEPOT = 'https://github.com/PIWI10/TailscaleConnect/blob/main/'
LIENS = {'https://tailremote.com/SKILL.md': DEPOT + 'SKILL.md', 'https://tailremote.com/privacy': DEPOT + 'SECURITY.md'}
# Jamais changés, où qu'ils soient.
GARDES = re.compile(r'''X-TailRemote-Local|x-tailremote-local|TAILREMOTE_\w+|_tailremote\._tcp|LewisOrton/[\w-]+
    |https?://(?:[\w-]+\.)*tailremote\.com|(?:dl|updates)\.tailremote\.com|HTTPS://DL\.TAILREMOTE\.COM
    |mises\ à\ jour\ de\ TailRemote|TailRemote\ updates\ are|TailRemote\ Contributors|import\ TailRemote|TailRemoteResEmbed|Sources/TailRemote|--product\ TailRemote|\$products/TailRemote
    |(?<=")service":\s*"tailremote"|(?<=\["service"\]\ as\?\ String\ ==\ )"tailremote"|(?<=str\("service"\)\ ==\ )"tailremote"
    |(?<=set\("service",\ )"tailremote"|(?<=\['service'\],)'tailremote\'''', re.X)
CHAINE = re.compile(r'"(?:\\.|[^"\\])*"')


def dans_une_chaine(s):
    s = s.replace('com.reddawn.tailremote', 'io.github.piwi10.tailscaleconnect')
    return s.replace('TailRemote', 'TailscaleConnect').replace('tailremote', 'tailscaleconnect')


def hors_chaine(s):
    s = s.replace('com.reddawn.tailremote', 'io.github.piwi10.tailscaleconnect')
    s = re.sub(r'(?<![A-Za-z0-9_$])TailRemote(?![A-Za-z0-9_])', 'TailscaleConnect', s)
    return re.sub(r'(?<![A-Za-z0-9_$])tailremote(?![A-Za-z0-9_])', 'tailscaleconnect', s)


def changer(ligne, code):
    gardes = []
    for vieux, neuf in LIENS.items():
        ligne = ligne.replace(vieux, neuf)

    def garder(m):
        gardes.append(m.group(0))
        return f'\x00{len(gardes) - 1}\x01'
    ligne = GARDES.sub(garder, ligne)
    if code:
        m = re.match(r'\s*(//|\*|/\*)', ligne)
        if not m:
            # Un commentaire en fin de ligne reste tel quel ; « // » à l'intérieur d'une chaîne n'en est pas un.
            sans = CHAINE.sub(lambda c: '\x02' * len(c.group(0)), ligne)
            fin = re.search(r'(?:^|\s)//', sans)
            coupe = fin.start() if fin else len(ligne)
            debut, reste = ligne[:coupe], ligne[coupe:]
            out, i = [], 0
            for c in CHAINE.finditer(debut):
                out += [hors_chaine(debut[i:c.start()]), dans_une_chaine(c.group(0))]
                i = c.end()
            ligne = ''.join(out) + hors_chaine(debut[i:]) + reste
    elif not re.match(r'\s*#(?!!)', ligne):
        ligne = re.sub(r'"[^"]*"|\'[^\']*\'', lambda c: dans_une_chaine(c.group(0)), hors_chaine(ligne))
    return re.sub('\x00(\\d+)\x01', lambda m: gardes[int(m.group(1))], ligne)


def main():
    verifier = '--verifier' in sys.argv
    restes = []
    suivis = subprocess.run(['git', '-C', str(RACINE), 'ls-files', *DOSSIERS], capture_output=True, text=True, check=True).stdout.split('\n')
    for nom in filter(None, suivis):
        p = RACINE / nom
        if nom in EXCLUS or p.suffix not in CODE | TEXTE or not p.is_file():
            continue
        octets = p.read_bytes()
        try:
            avant = octets.decode('utf-8')
        except UnicodeDecodeError:
            continue
        apres = '\n'.join(changer(l, p.suffix in CODE) for l in avant.split('\n'))
        if apres != avant:
            restes.append(nom)
            if not verifier:
                p.write_bytes(apres.encode('utf-8'))
    for vieux, neuf in RENOMMES.items():
        if (RACINE / vieux).exists():
            restes.append(vieux)
            if not verifier:
                subprocess.run(['git', '-C', str(RACINE), 'mv', vieux, neuf], check=True)
    print(f"{len(restes)} fichier(s) {'à changer' if verifier else 'changé(s)'}")
    if verifier and restes:
        print('\n'.join(restes[:20]))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
