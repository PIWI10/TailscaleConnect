#!/usr/bin/env python3
"""TailscaleConnect : cherche les textes français restés sans traduction, sur Linux, Windows et macOS.

    scripts/tailscaleconnect-langue.py             contrôle les fichiers, échoue s'il manque une traduction
    scripts/tailscaleconnect-langue.py --essai     plante des oublis dans une copie en mémoire et vérifie qu'ils sont trouvés
    scripts/tailscaleconnect-langue.py --textes    liste les paires « anglais | français » par système

Chaque texte est écrit une fois, avec ses deux langues côte à côte : tsc_t("English", "Français") en C, texte(…) sous Windows,
TsLangue.t(…) sous macOS, t(…) en Python et en shell ; le widget lit i18n/en.json et i18n/fr.json. Hors de ces paires, aucune
chaîne ne doit être en français, sauf ce qui n'est jamais montré : clés et états JSON, événements du journal, noms de fichiers."""
import ast
import json
import re
import subprocess
import sys
from collections import namedtuple
from pathlib import Path

RACINE = Path(__file__).resolve().parent.parent
WIDGET = 'omarchy/piwi.tailscaleconnect/'
SYSTEMES = [('commun', r'shared/tsconnect/.*\.[ch]$'), ('Windows', r'windows/.*\.(cpp|h|c)$'), ('macOS', r'macos/Sources/.*\.(swift|c|h)$'),
            ('Linux', r'linux/(src|include)/.*\.[ch]$|linux/packaging/tailscaleconnect/.*\.(py|sh|desktop)$'), ('page', r'web/tsconnect-.*\.js$'), ('widget', re.escape(WIDGET) + r'.*\.(qml|js|json)$')]
# Les deux derniers : les tables de TailRemote, dix langues chacune, qui suivent déjà la langue du système.
IGNORES = re.compile(r'(^|/)(test_|third_party/|vendor/)|/Tests/|windows/host/I18n\.cpp$|/UI/AppLanguage(Strings)?\.swift$')
PAIRES = {'tsc_t', 'texte', 'TsLangue.t'}
# La table des textes du journal : écrits en français dans le fichier, traduits à l'affichage. Un texte du journal absent de la table est un oubli.
TABLE = 'shared/tsconnect/tsc_langue.c'
EXEMPTS = {
    'demande #f0b45a': "nom d'une icône et sa couleur",
    'Fenêtre': 'titre de menu cherché par macOS dans plusieurs langues',
    'fenêtre': "d'où vient la réponse, écrit dans le journal, jamais montré",
    'sans demander': 'idem',
    '文件 café.png': "essai de noms de fichiers de TailRemote",
}
# Mots écrits pareil dans les deux langues : ils ne prouvent rien.
FAUX_AMIS = {'direct', 'image', 'sans', 'font', 'port', 'plus', 'par', 'locale', 'simple', 'service', 'session', 'machine'}
TOUJOURS = set('le la les un une des du de et ou est sont pas pour avec dans sur ce cette qui que ton ta tes son sa ne se oui aucun aucune vers'.split())
ACCENTS = re.compile(r'[àâçéèêëîïôùûœÀÂÇÉÈÊËÎÏÔÙÛŒ«»]')
MOT = re.compile(r"[A-Za-zÀ-ÿœŒ]+")
MARQUE = re.compile(r'%(?:\d+\$)?[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcsSp]')
Chaine = namedtuple('Chaine', 'ligne texte role appel')      # role : 0 anglais, 1 français, None hors d'une paire


def fichiers():
    noms = subprocess.run(['git', 'ls-files', '-co', '--exclude-standard'], cwd=RACINE, capture_output=True, text=True, check=True).stdout.split('\n')
    for nom in sorted(set(noms)):
        if IGNORES.search(nom) or not (RACINE / nom).is_file(): continue
        for systeme, motif in SYSTEMES:
            if re.match(motif, nom): yield systeme, nom, (RACINE / nom).read_text(encoding='utf-8', errors='replace'); break


def lire_code(s, swift):
    """Les chaînes d'un fichier C, C++, Swift, QML ou JavaScript, avec leur place dans une paire. Les commentaires sont sautés."""
    sorties, i, n = [], 0, len(s)
    pile, appels = [], 0                                       # [nom de la fonction, rang de l'argument, numéro]

    def role():
        for nom, rang, numero in reversed(pile):
            if nom in PAIRES: return rang, numero
        return None, 0

    def interpolation(j):                                      # Swift : le code entre \( et sa parenthèse
        profondeur, d = 1, j
        while j < n and profondeur:
            if s[j] == '"': j = fin_chaine(j) - 1
            elif s[j] == '(': profondeur += 1
            elif s[j] == ')': profondeur -= 1
            j += 1
        return j, s[d:j - 1]

    def fin_chaine(j):
        g = '"""' if s.startswith('"""', j) else s[j]; j += len(g)
        while j < n and not s.startswith(g, j):
            if s[j] == '\\': j = interpolation(j + 2)[0] if swift and s[j + 1:j + 2] == '(' else j + 2
            elif s[j] == '\n' and len(g) == 1: return j
            else: j += 1
        return j + len(g)

    while i < n:
        c = s[i]
        if s.startswith('//', i): i = s.find('\n', i) if '\n' in s[i:] else n; continue
        if s.startswith('/*', i): f = s.find('*/', i); i = n if f < 0 else f + 2; continue
        if c == '"' or c == "'" and not swift:
            brut = re.search(r'R$', s[max(0, i - 2):i]) and c == '"' and re.match(r'"([^()\s]{0,16})\(', s[i:])
            if brut: f = s.index(')' + brut[1] + '"', i) + len(brut[1]) + 2
            else: f = fin_chaine(i)
            if c == '"' or f - i > 4:
                rang, numero = role(); contenu = s[i + 1:f - 1]; premier = len(sorties)
                sorties.append([s.count('\n', 0, i) + 1, contenu, rang, numero])
                if swift:                                      # le code écrit dans une interpolation se lit à part
                    seul, k = '', 0
                    while (m := re.search(r'\\\(', contenu[k:])):
                        d = k + m.end(); fin, dedans = interpolation(i + 1 + d); seul += contenu[k:d - 2] + '%s'; k = fin - i - 1
                        appels += 1; ici = appels * 100000
                        sorties += [[s.count('\n', 0, i) + 1, x.texte, *((rang, numero) if x.role is None else (x.role, ici + x.appel))] for x in lire_code(dedans, True)]
                    sorties[premier][1] = seul + contenu[k:]
            i = f; continue
        if c in '([{':
            m = re.search(r'([A-Za-z_][\w.:]*)\s*$', s[max(0, i - 60):i]) if c == '(' else None
            nom = m[1].split('::')[-1] if m else ''; appels += 1
            pile.append([nom, 0, appels])
        elif c in ')]}' and pile: pile.pop()
        elif c == ',' and pile: pile[-1][1] += 1
        elif c == ';' and pile and pile[-1][0] == '': pile[-1][1] = 0
        i += 1
    # « "a" "b" » : le compilateur colle les morceaux, le contrôle aussi.
    return [Chaine(l, t, r, a) for l, t, r, a in sorties]


def lire_python(s):
    arbre, sorties, vus = ast.parse(s), [], set()

    def texte(n):
        if isinstance(n, ast.JoinedStr): return ''.join(v.value if isinstance(v, ast.Constant) else '%s' for v in n.values)
        return n.value if isinstance(n, ast.Constant) and isinstance(n.value, str) else None

    def voir(n, rang=None, appel=0):
        if id(n) in vus: return
        vus.add(id(n)); t = texte(n)
        if t is not None: sorties.append(Chaine(n.lineno, t, rang, appel))
        if isinstance(n, ast.Expr) and isinstance(n.value, ast.Constant): return      # commentaire de tête d'une fonction
        if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id == 't':
            for r, a in enumerate(n.args): voir(a, r, id(n))
            return
        for e in ast.iter_child_nodes(n):
            if not (isinstance(n, ast.JoinedStr) and isinstance(e, ast.Constant)): voir(e, rang, appel)
    voir(arbre); return sorties


def lire_shell(s):
    sorties = []
    s = re.sub(r'(?m)(^|\s)#[ !].*$', r'\1', s)
    chaine = r'"(?:\\.|[^"\\])*"|\'[^\']*\''

    def paire(m):
        for r in (1, 2): sorties.append(Chaine(s.count('\n', 0, m.start()) + 1, m[r][1:-1], r - 1, m.start() + 1))
        return '\n' * m[0].count('\n')
    reste = re.sub(rf'(?<![\w$.-])(?:t|dire)\s+({chaine})\s+(?:\\\n\s*)?({chaine})', paire, s)
    for m in re.finditer(chaine, reste): sorties.append(Chaine(reste.count('\n', 0, m.start()) + 1, m[0][1:-1], None, 0))
    for i, l in enumerate(re.sub(chaine, lambda m: '\n' * m[0].count('\n'), reste).split('\n')):
        if ACCENTS.search(re.sub(r'\s#.*', '', l)): sorties.append(Chaine(i + 1, l, None, 0))
    return sorties


def lire(nom, s):
    if nom.endswith('.py'): return lire_python(s)
    if nom.endswith('.sh'): return lire_shell(s)
    if nom.endswith('.desktop'):      # « Name=… » en anglais, « Name[fr]=… » en français
        out = []
        for i, l in enumerate(s.split('\n')):
            m = re.match(r'(Name|Comment|GenericName)(\[fr\])?=(.*)', l)
            if m and m[3] != 'TailscaleConnect': out.append(Chaine(i + 1, m[3], 1 if m[2] else 0, {'N': 1, 'C': 2, 'G': 3}[m[1][0]] + 10 * s.count('\n[', 0, s.find(l))))
        return out
    return lire_code(s, nom.endswith('.swift'))


def controler(lus):
    """Les défauts trouvés, et les paires par système."""
    fautes, paires, francais, anglais = [], {}, set(), set()
    for _, nom, s in lus:      # ces fonctions rendent le pointeur reçu : Swift a déjà libéré le texte quand il lit la réponse
        if nom.endswith('.swift'):
            for m in re.finditer(r'String\(cString: tsc_(?:commande|option|commande_montree|journal_traduit|etat_montre|date_montree)\(', s):
                fautes.append((nom, s.count('\n', 0, m.start()) + 1, 'réponse lue trop tard (passer par TsLangue)', m[0]))
    chaines = {nom: lire(nom, s) for _, nom, s in lus if not nom.endswith('.json')}
    systemes = {nom: systeme for systeme, nom, _ in lus}
    for nom, liste in chaines.items():
        groupes = {}
        for c in liste:
            if c.role in (0, 1): groupes.setdefault(c.appel, {}).setdefault(c.role, []).append(c)
        for g in groupes.values():
            if 0 not in g or 1 not in g:
                c = next(iter(g.values()))[0]
                if min(g) == 1 or MOT.search(c.texte): fautes.append((nom, c.ligne, 'paire incomplète', c.texte))
                continue
            en, fr = (' '.join(c.texte for c in g[r]) for r in (0, 1)); ligne = g[0][0].ligne
            paires.setdefault(systemes[nom], []).append((en, fr))
            anglais |= {m.lower() for m in MOT.findall(en)}; francais |= {m.lower() for m in MOT.findall(fr)}
            if nom.endswith(('.c', '.h', '.cpp')) and MARQUE.findall(en) != MARQUE.findall(fr): fautes.append((nom, ligne, 'les %… ne correspondent pas', f'{en} | {fr}'))
            if en == fr and len(MOT.findall(MARQUE.sub('', en))) > 1: fautes.append((nom, ligne, 'même texte dans les deux langues', en))
            if ACCENTS.search(en): fautes.append((nom, ligne, 'accent dans le texte anglais', en))
    catalogues = {nom.rsplit('/', 1)[1][:-5]: json.loads(s) for _, nom, s in lus if '/i18n/' in nom}
    if catalogues:
        en, fr = catalogues.get('en', {}), catalogues.get('fr', {}); plat = lambda v: ' '.join(v.values()) if isinstance(v, dict) else v
        for cle in sorted(set(en) ^ set(fr)): fautes.append((WIDGET + 'i18n', 0, 'clé dans une seule langue', cle))
        for cle in sorted(set(en) & set(fr)):
            a, b = plat(en[cle]), plat(fr[cle]); paires.setdefault('widget', []).append((a, b))
            anglais |= {m.lower() for m in MOT.findall(a)}; francais |= {m.lower() for m in MOT.findall(b)}
            if set(re.findall(r'%\d', a)) != set(re.findall(r'%\d', b)): fautes.append((WIDGET + 'i18n', 0, 'les %1 ne correspondent pas', cle))
            if ACCENTS.search(a): fautes.append((WIDGET + 'i18n/en.json', 0, 'accent dans le texte anglais', a))
        source = '\n'.join(s for _, nom, s in lus if nom.endswith('.qml') and nom.startswith(WIDGET))
        appelees = set(re.findall(r'strings\.tn?\(\s*"([\w.]+)"', source)) | {c for m in re.findall(r'strings\.tn?\(([^)]*\?[^)]*)\)', source) for c in re.findall(r'"([\w.]+)"', m)}
        for cle in sorted(appelees - set(en)): fautes.append((WIDGET, 0, 'clé utilisée mais absente de en.json', cle))
        for cle in sorted(set(en) - appelees):
            if f'"{cle}"' not in source: fautes.append((WIDGET + 'i18n/en.json', 0, 'clé jamais utilisée', cle))
    # Le français se reconnaît à ses accents, et aux mots que nos textes français emploient et que nos textes anglais n'emploient jamais.
    mots = {m for m in francais - anglais - FAUX_AMIS if len(m) > 2} | TOUJOURS - {'pas', 'est', 'son', 'des', 'sur'}
    journal = {c.texte for c in lire_code(next(s for _, nom, s in lus if nom == TABLE), False)}
    for nom, liste in chaines.items():
        if nom.endswith('/tsc_langue.c'): continue
        for c in liste:
            t = re.sub(r'\\u?\{?[0-9A-Fa-f]*\}?', ' ', c.texte) if c.role is None else c.texte
            t = re.sub(r'(tailscaleconnect|\$COMMANDE) (\([a-z|]+\)|[a-z]+)', '', t)      # une commande citée n'est pas du texte
            trouves = [m for m in MOT.findall(t) if m.lower() in mots]
            if c.role == 0 and trouves and len(trouves) * 3 >= len(MOT.findall(t)) and (t in TOUJOURS or not re.fullmatch('[a-z_]+', t)): fautes.append((nom, c.ligne, 'texte anglais qui semble français', c.texte))
            if c.role is not None or c.texte in EXEMPTS or c.texte.removeprefix(', ') in journal or re.fullmatch(r'[A-Z0-9_]+', c.texte): continue
            if len(trouves) * 5 < len(MOT.findall(t)): trouves = []      # un mot par hasard dans du code
            code = re.fullmatch(r'[a-z0-9_./:%\-=?&{}\[\]",\\ ]*', t) and (' ' not in t.strip() or '\\"' in c.texte or '"' in t)      # clé, route, état : pas une phrase
            if ACCENTS.search(t) or trouves and not code and (' ' in t.strip() or t[:1].isupper()): fautes.append((nom, c.ligne, 'français sans traduction', c.texte))
    return fautes, paires


def essai(lus):
    """Le contrôle trouve-t-il un oubli ? Un par langage, un par sorte de défaut."""
    plants = [
        ('linux/src/main.c', '\nvoid x(void) { puts("La commande a échoué"); }\n', 'français sans traduction'),
        ('linux/src/main.c', '\nvoid x(void) { puts("Refuser cette demande"); }\n', 'français sans traduction'),
        ('linux/src/main.c', '\nvoid x(void) { printf(tsc_t("%s minutes, %d", "%s minutes"), a, b); }\n', 'les %… ne correspondent pas'),
        ('linux/src/main.c', '\nvoid x(void) { puts(tsc_t("Refuser cette demande", "Refuser cette demande")); }\n', 'même texte dans les deux langues'),
        ('linux/src/main.c', '\nvoid x(void) { puts(tsc_t("Refuser la demande", "Refuser cette demande")); }\n', 'texte anglais qui semble français'),
        ('shared/tsconnect/tsc_garde.c', '\nvoid x(void) { noter(g, "refuse", 0, 0, "parti sans prévenir"); }\n', 'français sans traduction'),
        ('windows/host/TsGardeMenu.cpp', '\nvoid x() { y(L"Tout couper"); }\n', 'français sans traduction'),
        ('macos/Sources/TailRemote/TsGardeMenu.swift', '\nfunc x() { y("Appareils autorisés") }\n', 'français sans traduction'),
        ('macos/Sources/TailRemote/TsGardeMenu.swift', '\nfunc x() { y(TsLangue.t("Remove \\(z ? "le" : "la") device", "Retirer l\'appareil")) }\n', 'texte anglais qui semble français'),
        ('macos/Sources/TailRemote/CLI.swift', '\nfunc x(_ m: String) { y(String(cString: tsc_option(m))) }\n', 'réponse lue trop tard (passer par TsLangue)'),
        ('linux/packaging/tailscaleconnect/appli.py', '\ndef x(): return "Copier le lien"\n', 'français sans traduction'),
        ('linux/packaging/tailscaleconnect/menu.sh', '\necho "Bureau à distance"\n', 'français sans traduction'),
        (WIDGET + 'GlassPopup.qml', '\n// \nText { text: "Lancer au démarrage" }\n', 'français sans traduction'),
        (WIDGET + 'GlassPopup.qml', '\nText { text: strings.t("cle.absente") }\n', 'clé utilisée mais absente de en.json')]
    rates = 0
    for cible, ajout, attendu in plants:
        assert any(nom == cible for _, nom, _ in lus), cible
        fautes, _ = controler([(sy, nom, s + ajout if nom == cible else s) for sy, nom, s in lus])
        ok = any(f[2] == attendu and (cible.startswith(f[0]) or f[0] == cible) for f in fautes); rates += not ok
        print(f"  {'ok   ' if ok else 'RATÉ '} {cible.rsplit('/', 1)[1]} : {attendu}")
    return rates


if __name__ == '__main__':
    lus = list(fichiers()); fautes, paires = controler(lus)
    if '--textes' in sys.argv:
        for systeme, liste in paires.items():
            print(f'\n== {systeme} ({len(liste)})')
            for en, fr in liste: print(f'  {en} | {fr}'.replace('\n', '⏎'))
    for nom, ligne, quoi, texte in fautes: print(f'{nom}:{ligne} : {quoi} : {texte[:140]!r}')
    rates = essai(lus) if '--essai' in sys.argv else 0
    print(f"{sum(map(len, paires.values()))} textes dans les deux langues ({', '.join(f'{k} {len(v)}' for k, v in paires.items())}) ; {len(fautes)} défaut(s)")
    sys.exit(bool(fautes or rates))
