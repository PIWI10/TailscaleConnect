import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

// Le script posé dans la page par « tailscaleconnect regarder », dans un faux navigateur.
const source = readFileSync(new URL('../linux/src/host/tsconnect_regarder.js', import.meta.url), 'utf8');

function page(adresse = 'https://bureau.exemple.ts.net:7443/display/1') {
  const p = { envoyes: [], requetes: [], xhr: [], recharges: 0, canaux: [] };
  class RTCDataChannel {
    constructor() { this.ecoutes = []; }
    send(d) { p.envoyes.push(d); }
    addEventListener(nom, f) { if (nom === 'message') this.ecoutes.push(f); }
    recevoir(data) { this.ecoutes.forEach((f) => f({ data })); }
  }
  class RTCPeerConnection { createDataChannel() { const c = new RTCDataChannel(); p.canaux.push(c); return c; } }
  class XMLHttpRequest { open(m, u) { p.xhr.push(`${m} ${u}`); } }
  const window = { fetch: async (u, o = {}) => { p.requetes.push({ u: String(u), methode: o.method || 'GET', corps: o.body }); return 'ok'; } };
  const location = new URL(adresse);
  const g = {
    window, RTCDataChannel, RTCPeerConnection, XMLHttpRequest, URL, Request, JSON, Promise, TypeError, Set, String,
    navigator: { sendBeacon: () => true }, document: { addEventListener() {} }, setTimeout: (f) => f(),
    location: { protocol: location.protocol, origin: location.origin, href: location.href, reload: () => { p.recharges += 1; } },
  };
  vm.runInNewContext(source, g);
  return Object.assign(p, g);
}

test('ni souris, ni clavier, ni texte ne partent', () => {
  const p = page();
  const canal = new p.RTCPeerConnection().createDataChannel('input');
  canal.send(new Uint8Array([1, 2, 3]));
  canal.send(new ArrayBuffer(8));
  canal.send(JSON.stringify({ type: 'text', text: 'secret' }));
  canal.send('video-ready');
  canal.send('request-keyframe');
  assert.deepEqual(p.envoyes, ['video-ready', 'request-keyframe']);
});

test("la session s'ouvre sans l'identifiant qui ferait fermer celle des autres", async () => {
  const p = page();
  await p.window.fetch('/api/offer', { method: 'POST', body: JSON.stringify({ sdp: 'x', clientId: 'moi', switchDirection: true, fps: 60 }) });
  assert.deepEqual(JSON.parse(p.requetes[0].corps), { sdp: 'x', fps: 60 });
});

test('lire et gérer sa propre session reste possible', async () => {
  const p = page();
  await p.window.fetch('/api/status');
  await p.window.fetch('/api/sessions/abc/stream', { method: 'POST', body: '{}' });
  await p.window.fetch('/api/sessions/abc', { method: 'DELETE', keepalive: true });
  assert.equal(p.requetes.length, 3);
});

test("rien d'autre ne passe : écran, fichiers, réglages, autre site", async () => {
  const p = page();
  const refus = [
    ['/api/displays/1/mode', { method: 'POST' }], ['/api/displays', { method: 'POST' }], ['/api/displays/virtual', { method: 'DELETE' }],
    ['/api/files/upload', { method: 'POST' }], ['/api/settings', { method: 'POST' }], ['/api/update/install', { method: 'post' }],
    ['/api/sessions/abc/../../settings', { method: 'POST' }], ['https://ailleurs.exemple/api/offer', { method: 'POST', body: '{}' }],
    [new Request('https://bureau.exemple.ts.net:7443/api/displays', { method: 'POST' }), {}],
  ];
  for (const [u, o] of refus) await assert.rejects(p.window.fetch(u, o), /regarder seulement/);
  assert.equal(p.requetes.length, 0);
  assert.throws(() => new p.XMLHttpRequest().open('POST', '/api/files/upload'), /regarder seulement/);
  assert.equal(p.navigator.sendBeacon('/x'), false);
});

test("remplacé par celui qui prend la main : on revient. Coupé par l'autre ordinateur : on n'insiste pas", () => {
  const p = page();
  const canal = new p.RTCPeerConnection().createDataChannel('input');
  canal.recevoir('session-ended');
  assert.equal(p.recharges, 0);
  canal.recevoir('session-replaced');
  canal.recevoir('session-replaced');
  assert.equal(p.recharges, 1);
});

test('page vide de départ : rien n’est touché', () => {
  const p = page('about:blank');
  new p.RTCDataChannel().send('x');
  assert.deepEqual(p.envoyes, ['x']);
});
