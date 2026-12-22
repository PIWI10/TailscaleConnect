import assert from 'node:assert/strict';
import test from 'node:test';
import { creerReprise } from '../web/tsconnect-ecran.js';

function banc() {
  const b = { t: 0, recharges: 0 };
  b.reprendre = creerReprise(() => { b.recharges += 1; }, { maintenant: () => b.t, attendre: (f) => f() });
  return b;
}

test('écran disparu : la liste des écrans est relue une fois', () => {
  const b = banc();
  assert.equal(b.reprendre({ status: 404 }), true);
  assert.equal(b.recharges, 1);
});

test('toujours aucun écran : pas de boucle, puis nouvel essai plus tard', () => {
  const b = banc();
  b.reprendre({ status: 404 });
  b.t = 700;
  assert.equal(b.reprendre({ status: 404 }), false);
  b.t = 11000;
  assert.equal(b.reprendre({ status: 404 }), true);
  assert.equal(b.recharges, 2);
});

test('les autres refus restent des refus (garde, jeton, coupure réseau)', () => {
  const b = banc();
  for (const erreur of [{ status: 403 }, { status: 401 }, { status: 503 }, new Error('réseau'), undefined]) {
    assert.equal(b.reprendre(erreur), false);
  }
  assert.equal(b.recharges, 0);
});
