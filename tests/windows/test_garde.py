"""TailscaleConnect : la garde, vérifiée sur l'hôte Windows complet (routes de production), avec un tailnet inventé.

    python tests/windows/test_garde.py --host chemin/tailscaleconnect-http-test.exe

Le relais de Tailscale est imité par les en-têtes Host et X-Forwarded-For : seul le programme d'essai l'accepte."""
import http.client
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

EXE = None
if '--host' in sys.argv:
    i = sys.argv.index('--host')
    EXE = Path(sys.argv[i + 1])
    del sys.argv[i:i + 2]

NOM = 'atelier.exemple.ts.net:7443'
TEL, TEL6, TAB, NAS, FAUX = '100.64.0.9', 'fd7a:115c:a1e0::9', '100.64.0.10', '100.64.0.11', '100.64.0.12'
TAILNET = [
    {'ip': TEL, 'dns': 'telephone.exemple.ts.net', 'id': 'nTEL'},
    {'ip': TEL6, 'dns': 'telephone.exemple.ts.net', 'id': 'nTEL'},
    {'ip': TAB, 'dns': 'tablette.exemple.ts.net', 'id': 'nTAB'},
    {'ip': NAS, 'dns': 'nas.exemple.ts.net', 'id': 'nNAS'},
    {'ip': FAUX, 'dns': 'telephone.exemple.ts.net', 'id': 'nFAUX'},
]
REGLAGES = {'appareils': {'telephone': {'controle': True}, 'tablette': {'controle': False}}}


class Garde(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='tsconnect-garde-')
        d = Path(self.tmp.name).resolve()
        for n in ('Web', 'fichiers', 'garde'):
            (d / n).mkdir()
        (d / 'Web/index.html').write_text('<!doctype html><title>page privee</title>')
        (d / 'Web/app.js').write_text('// code')
        self.d, self.reglages, self.cle = d, d / 'garde/garde.json', d / 'local.key'
        (d / 'tailnet.json').write_text(json.dumps(TAILNET))
        self.lancer()

    def lancer(self, reglages=REGLAGES):
        if reglages is not None:
            self.reglages.write_text(json.dumps(reglages))
        self.p = subprocess.Popen([str(EXE), str(self.d / 'Web'), str(self.d / 'fichiers'), str(self.cle), str(self.d / 'tailnet.json'),
                                   str(self.d / 'garde')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                  env={**os.environ, 'TSCONNECT_LANGUE': 'en'})
        self.port = int(self.p.stdout.readline())
        time.sleep(0.3)

    def fermer(self):
        if self.p.poll() is None:
            self.p.stdin.write('\n')
            self.p.stdin.flush()
            self.p.wait(15)
        for f in (self.p.stdin, self.p.stdout, self.p.stderr):
            f.close()

    def tearDown(self):
        self.fermer()
        self.tmp.cleanup()

    def requete(self, methode, chemin, entetes, corps=None, delai=20, port=None):
        c = http.client.HTTPConnection('127.0.0.1', port or self.port, timeout=delai)
        try:
            c.putrequest(methode, chemin, skip_host=True, skip_accept_encoding=True)
            for k, v in entetes.items():
                c.putheader(k, v)
            octets = json.dumps(corps).encode() if corps is not None else b''
            if methode != 'GET':
                c.putheader('Content-Length', str(len(octets)))
            c.endheaders(octets)
            r = c.getresponse()
            return r.status, r.read().decode('utf-8', 'replace')
        finally:
            c.close()

    def distant(self, ip, methode='GET', chemin='/', corps=None, delai=20):
        e = {'Host': NOM, 'X-Forwarded-For': ip}
        if methode != 'GET':
            e['Origin'] = 'https://' + NOM
        return self.requete(methode, chemin, e, corps, delai)

    def local(self, methode, chemin, corps=None):
        hote = f'127.0.0.1:{self.port}'
        return self.requete(methode, chemin, {'Host': hote, 'Origin': 'http://' + hote,
                                              'X-TailRemote-Local': self.cle.read_text().strip()}, corps)

    def decider(self, nom, decision):
        s, r = self.local('POST', '/api/tailscaleconnect/decision', {'appareil': nom, 'decision': decision})
        self.assertEqual(s, 200)
        return json.loads(r)['appareils_modifies']

    def etat(self):
        s, r = self.local('GET', '/api/tailscaleconnect/etat')
        self.assertEqual(s, 200)
        return json.loads(r)

    def attendre(self, nom):
        for _ in range(100):
            if any(v['nom'] == nom and v['etat'] == 'en_attente' for v in self.etat()['vus']):
                return
            time.sleep(0.05)
        self.fail('aucune demande en attente pour ' + nom)

    def accepter(self, ip, nom):
        recu = []
        t = threading.Thread(target=lambda: recu.append(self.distant(ip)))
        t.start()
        self.attendre(nom)
        self.assertEqual(recu, [], 'la page ne doit pas partir avant l’accord')
        self.assertEqual(self.decider(nom, 'accepter'), 1)
        t.join(10)
        self.assertEqual(recu[0][0], 200)
        self.assertIn('page privee', recu[0][1])

    def journal(self):
        return [json.loads(l) for l in (self.d / 'garde/journal.jsonl').read_text(encoding='utf-8').splitlines()]

    def test_appareil_hors_liste(self):
        for chemin in ('/', '/app.js', '/api/status', '/api/device'):
            s, r = self.distant(NAS, chemin=chemin)
            self.assertEqual(s, 403, chemin)
            self.assertNotIn('page privee', r)
        self.assertEqual(self.distant('100.64.0.99')[0], 403)
        e = [j for j in self.journal() if j['evenement'] == 'refuse_inconnu']
        self.assertEqual((e[0]['appareil'], e[0]['ip']), ('nas', NAS))

    def test_accord_puis_coupure(self):
        self.assertEqual(self.distant(TEL, chemin='/app.js')[0], 200)
        self.assertEqual(self.decider('telephone', 'accepter'), 0)          # rien en attente : rien d'accordé
        self.accepter(TEL, 'telephone')
        self.assertEqual(self.distant(TEL, chemin='/api/status')[0], 200)
        self.assertEqual(self.distant(TEL6)[0], 200)                        # même appareil en IPv6 : pas de deuxième demande
        s, _ = self.local('POST', '/api/tailscaleconnect/couper', {})
        self.assertEqual(s, 200)
        self.assertEqual(self.distant(TEL)[0], 403)
        self.assertEqual([j['evenement'] for j in self.journal()][-1], 'coupure')

    def test_refus(self):
        recu = []
        t = threading.Thread(target=lambda: recu.append(self.distant(TEL)[0]))
        t.start()
        self.attendre('telephone')
        self.assertEqual(self.decider('telephone', 'refuser'), 1)
        t.join(10)
        self.assertEqual(recu, [403])
        self.assertEqual(self.distant(TEL)[0], 403)

    def test_nom_vole(self):
        self.accepter(TEL, 'telephone')
        s, r = self.distant(FAUX)
        self.assertEqual(s, 403)
        self.assertIn('the name of an allowed device, but it is not that device', r)
        self.fermer()
        self.lancer(None)                                                    # l'épinglage survit à une relance, pas l'accord
        self.assertEqual(self.distant(FAUX)[0], 403)
        self.accepter(TEL, 'telephone')

    def test_regarder_seulement(self):
        self.accepter(TAB, 'tablette')
        self.assertEqual(self.distant(TAB, chemin='/api/status')[0], 200)
        for m, c in (('GET', '/api/clipboard'), ('POST', '/api/clipboard'), ('GET', '/api/drop-target'), ('POST', '/api/wake'),
                     ('POST', '/api/displays'), ('POST', '/api/files/upload'), ('GET', '/api/files/download?token=x'),
                     ('POST', '/api/control-state'), ('GET', '/api/displays/1/modes')):
            self.assertEqual(self.distant(TAB, m, c, {} if m == 'POST' else None)[0], 403, (m, c))
        self.assertNotEqual(self.distant(TAB, 'POST', '/api/offer', {})[0], 403)

    def test_reserve_au_pc(self):
        self.accepter(TEL, 'telephone')
        for m, c in (('POST', '/api/update/install'), ('POST', '/api/update/check'), ('POST', '/api/settings'), ('POST', '/api/direct'),
                     ('GET', '/api/peers'), ('GET', '/api/tailscaleconnect/etat'), ('POST', '/api/tailscaleconnect/decision'),
                     ('GET', '/api/tailscaleconnect/liste'), ('GET', '/api/tailscaleconnect/historique'), ('POST', '/api/tailscaleconnect/appareil'),
                     ('POST', '/api/tailscaleconnect/couper')):
            self.assertEqual(self.distant(TEL, m, c, {} if m == 'POST' else None)[0], 403, (m, c))
        hote = f'127.0.0.1:{self.port}'
        self.assertEqual(self.requete('GET', '/api/tailscaleconnect/etat', {'Host': hote})[0], 403)      # sans la clé locale
        self.assertEqual(self.requete('GET', '/api/tailscaleconnect/etat', {'Host': hote, 'X-TailRemote-Local': '0' * 64})[0], 403)

    def test_mises_a_jour_coupees(self):
        s, r = self.local('POST', '/api/update/check', {'manual': True})
        self.assertEqual(s, 200)
        self.assertEqual((json.loads(r)['ok'], json.loads(r)['updateAvailable']), (True, False))
        self.assertEqual(self.local('POST', '/api/update/install', {'manual': True})[0], 409)

    def test_reglages(self):
        self.accepter(TEL, 'telephone')
        self.reglages.write_text('{"appareils":')                            # abîmé : rien ne change
        time.sleep(0.1)
        self.assertEqual(self.distant(TEL)[0], 200)
        self.reglages.write_text(json.dumps({'appareils': {}}))              # retiré : effet immédiat
        time.sleep(0.1)
        self.assertEqual(self.distant(TEL)[0], 403)
        self.fermer()
        self.reglages.unlink()
        self.lancer(None)                                                    # aucun réglage : personne
        self.assertEqual(self.distant(TEL)[0], 403)
        self.assertEqual(json.loads(self.reglages.read_text())['appareils'], {})

    def test_langues_servies_par_ce_pc(self):
        (self.d / 'Web/i18n').mkdir()
        (self.d / 'Web/i18n/fr.json').write_text('{"a":"b"}')
        c = http.client.HTTPConnection('127.0.0.1', self.port, timeout=10)
        c.request('GET', '/i18n/fr.json?v=1', headers={'X-TailRemote-Local': self.cle.read_text().strip()})
        r = c.getresponse()
        self.assertEqual((r.status, r.getheader('Content-Type'), r.read()), (200, 'application/json', b'{"a":"b"}'))
        c.close()
        self.assertEqual(self.requete('GET', '/i18n/fr.json', {'Host': NOM, 'X-Forwarded-For': NAS})[0], 403)

    def test_reseau_local(self):
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        s, r = self.local('POST', '/api/direct', {'enabled': True, 'port': port})
        self.assertEqual(s, 200, r)
        jeton = json.loads(r).get('token', '')
        for chemin in ('/', f'/T/{jeton}', f'/?token={jeton}', '/app.js', '/api/status'):
            self.assertEqual(self.requete('GET', chemin, {'Host': f'127.0.0.1:{port}'}, port=port)[0], 403, chemin)
        self.reglages.write_text(json.dumps({**REGLAGES, 'reseau_local': True}))
        time.sleep(0.1)
        s, r = self.requete('GET', f'/?token={jeton}', {'Host': f'127.0.0.1:{port}'}, port=port)
        self.assertEqual(s, 403, 'bon jeton, mais appareil hors liste')
        self.assertIn('lan-127-0-0-1', json.dumps(self.journal()))

    def test_arret_pendant_une_demande(self):
        recu = []

        def demander():
            try:
                recu.append(self.distant(TEL, delai=30)[0])
            except OSError:
                recu.append(0)
        t = threading.Thread(target=demander)
        t.start()
        self.attendre('telephone')
        t0 = time.time()
        self.fermer()
        t.join(10)
        self.assertLess(time.time() - t0, 12)
        self.assertNotEqual(recu, [200])
        self.lancer(None)


    def appareil(self, nom, action):
        s, r = self.local('POST', '/api/tailscaleconnect/appareil', {'appareil': nom, 'action': action})
        self.assertEqual(s, 200, r)
        return json.loads(r)

    def test_liste(self):
        # Hors liste, puis ajouté pour regarder, puis toujours accepté : il entre sans rien demander, et sans rien toucher.
        self.assertEqual(self.distant(NAS)[0], 403)
        self.assertTrue(self.appareil('nas', 'regarder')['fait'])
        self.assertTrue(self.appareil('nas', 'toujours')['fait'])
        self.assertEqual(json.loads(self.reglages.read_text(encoding='utf-8'))['appareils']['nas'], {'controle': False, 'id': 'nNAS', 'sans_demander': True})
        self.assertEqual(self.distant(NAS)[0], 200)
        self.assertEqual(self.distant(NAS, 'GET', '/api/clipboard')[0], 403)
        liste = json.loads(self.local('GET', '/api/tailscaleconnect/liste')[1])['appareils']
        nas = next(a for a in liste if a['nom'] == 'nas')
        self.assertTrue(nas['autorise'] and nas['sans_demander'] and not nas['controle'])
        # Redemander, puis retirer.
        self.assertTrue(self.appareil('nas', 'demander')['fait'])
        self.assertTrue(self.appareil('nas', 'retirer')['fait'])
        self.assertEqual(self.distant(NAS)[0], 403)
        # Refus : deux appareils portent ce nom, inconnu, action ou nom douteux. Rien n'est écrit.
        avant = self.reglages.read_text(encoding='utf-8')
        for nom, action in (('inconnu', 'autoriser'), ('nas', 'toujours'), ('nas', 'tout'), ('a"b', 'autoriser'), ('', 'retirer')):
            r = self.appareil(nom, action)
            self.assertFalse(r['fait'], (nom, action))
            self.assertTrue(r['message'])
        self.assertEqual(self.reglages.read_text(encoding='utf-8'), avant)
        textes = [e['texte'] for e in json.loads(self.local('GET', '/api/tailscaleconnect/historique')[1])['evenements']]
        for t in ('removed from the list', 'gets in without asking', 'allowed: watch only'):
            self.assertIn(t, textes)

    def test_regarder_juge_la_requete_en_attente(self):
        recu = []
        t = threading.Thread(target=lambda: recu.append(self.distant(TEL, 'GET', '/api/clipboard', delai=30)[0]))
        t.start()
        self.attendre('telephone')
        s, _ = self.local('POST', '/api/tailscaleconnect/decision', {'appareil': 'telephone', 'decision': 'accepter', 'regarder': True})
        t.join(10)
        self.assertEqual((s, recu), (200, [403]))


if __name__ == '__main__':
    unittest.main(verbosity=2)
