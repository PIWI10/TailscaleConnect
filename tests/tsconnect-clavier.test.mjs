// TailscaleConnect : clavier tactile lu par différences. Un faux PC applique ce que la page envoie ; à la fin, son
// texte doit être celui du téléphone.
import test from 'node:test';
import assert from 'node:assert/strict';
import { GARDE, difference, installerClavier } from '../web/tsconnect-clavier.js';

function banc({ raccourci = () => false } = {}) {
  const ecoutes = new Map();
  const pc = { texte: '', envois: 0, effaces: 0 };
  const champ = {
    value: '',
    addEventListener: (t, f) => ecoutes.set(t, [...(ecoutes.get(t) ?? []), f]),
    setSelectionRange() {},
  };
  const emettre = (t, e = {}) => (ecoutes.get(t) ?? []).forEach((f) => f(e));
  const clavier = installerClavier({
    champ,
    envoyerTexte: (t) => { pc.texte += t; pc.envois++; },
    appuyer: (c) => {
      if (c === 'Enter') pc.texte += '\n';
      else if (c === 'Backspace') { pc.texte = [...pc.texte].slice(0, -1).join(''); pc.effaces++; }
    },
    combinaison: raccourci,
  });
  clavier.ouvrir();
  let base = '';
  return {
    pc, champ, clavier, emettre,
    debut() { base = champ.value; emettre('compositionstart'); },
    compose(mot) { champ.value = base + mot; emettre('input', { isComposing: true, inputType: 'insertCompositionText' }); },
    async fin(mot) { champ.value = base + mot; emettre('compositionend'); await new Promise((r) => setTimeout(r, 2)); },
    insere(t) { champ.value += t; emettre('input', { isComposing: false, inputType: 'insertText' }); },
    efface(n = 1) { champ.value = champ.value.slice(0, -n); emettre('input', { isComposing: false, inputType: 'deleteContentBackward' }); },
  };
}

test('les lettres partent pendant la composition, sans attendre la fin du mot', async () => {
  const b = banc();
  b.debut();
  for (const m of ['B', 'Bo', 'Bon']) b.compose(m);
  assert.equal(b.pc.texte, 'Bon');
  assert.equal(b.pc.envois, 3);
  await b.fin('Bonjour');
  b.insere(' ');
  assert.equal(b.pc.texte, 'Bonjour ');
  assert.equal(b.pc.effaces, 0);
});

test('correction automatique et accents : seule la fin du mot est reprise', async () => {
  const b = banc();
  b.debut();
  for (const m of ['t', 'tr', 'tre', 'tres']) b.compose(m);
  await b.fin('très');
  b.insere(' bien');
  assert.equal(b.pc.texte, 'très bien');
  assert.equal(b.pc.effaces, 2);
});

test('mot validé puis repris par le clavier (Retour arrière de Gboard)', async () => {
  const b = banc();
  b.debut(); b.compose('salit'); await b.fin('salut'); b.insere(' ');
  b.efface();
  // Gboard recompose le mot déjà écrit.
  b.champ.value = GARDE; b.debut(); b.champ.value = GARDE + 'salut';
  b.compose('salu'); await b.fin('salu');
  assert.equal(b.pc.texte, 'salu');
});

test('effacer dans un champ vide : un Retour arrière à chaque fois, indéfiniment', () => {
  const b = banc();
  b.pc.texte = 'x'.repeat(60);
  for (let i = 0; i < 50; i++) b.efface();
  assert.equal(b.pc.texte.length, 10);
});

test('appui long qui emporte plusieurs caractères invisibles : un seul Retour arrière', () => {
  assert.deepEqual(difference(GARDE, ''), { effacer: 1, ajouter: '' });
  assert.deepEqual(difference(GARDE + 'ab', GARDE.slice(5)), { effacer: 2, ajouter: '' });
});

test('emoji : jamais coupé en deux', () => {
  assert.deepEqual(difference(GARDE + 'a😀', GARDE + 'a😁'), { effacer: 1, ajouter: '😁' });
  const b = banc();
  b.insere('😀'); b.efface(2);
  assert.equal(b.pc.texte, '');
});

test('Entrée part comme une touche, et le champ repart vide', () => {
  const b = banc();
  b.insere('ls -la'); b.insere('\n'); b.insere('pwd');
  assert.equal(b.pc.texte, 'ls -la\npwd');
  assert.equal(b.champ.value, GARDE + 'pwd');
});

test('Ctrl armé : la lettre est un raccourci, le clavier ne la garde pas', async () => {
  const vus = [];
  let arme = true;
  const b = banc({ raccourci: (t) => { if (!arme) return false; arme = false; vus.push(t); return true; } });
  b.debut(); b.compose('c');
  assert.deepEqual(vus, ['c']);
  assert.equal(b.champ.value, GARDE);
  b.emettre('compositionend'); await new Promise((r) => setTimeout(r, 2));
  b.debut(); b.compose('o'); await b.fin('ok');
  assert.equal(b.pc.texte, 'ok');
});

test('après un toucher ailleurs, rien de l’ancien texte n’est effacé sur le PC', async () => {
  const b = banc();
  b.debut(); b.compose('bonjour');
  b.clavier.oublier();
  b.emettre('compositionend'); await new Promise((r) => setTimeout(r, 2));
  b.debut(); b.compose('x'); await b.fin('x');
  assert.equal(b.pc.texte, 'bonjourx');
  assert.equal(b.pc.effaces, 0);
});

test('japonais : seulement le mot choisi', async () => {
  const b = banc();
  b.debut(); b.compose('に'); b.compose('にほん');
  assert.equal(b.pc.texte, '');
  await b.fin('日本');
  assert.equal(b.pc.texte, '日本');
});
