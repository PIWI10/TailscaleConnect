// TailscaleConnect : clavier tactile (Android, iPhone, tablette).
//
// Un clavier tactile n'envoie pas des touches : il compose un mot, le reprend, le corrige, dans le champ de texte. Attendre
// la fin de chaque mot puis vider le champ (méthode d'origine) retardait tout et déréglait le clavier, qui croyait son
// texte toujours là : lettres perdues ou répétées. Ici le champ garde le texte, et chaque changement part tout de suite
// sous forme de différence avec ce que le PC a déjà reçu : des Retour arrière, puis les lettres.

import { isClipboardShortcut } from './input-soft-keyboard.js';

// Caractères invisibles en tête du champ : Retour arrière a toujours quelque chose à effacer, même « champ vide ».
export const GARDE = '\u200b'.repeat(24);
const LONGUEUR_MAX = 400;   // au-delà, on repart d'un champ vide dès que rien n'est en cours de composition

// Écritures composées (pinyin, kana, bopomofo, hangul) : les étapes intermédiaires n'ont pas à être tapées sur le PC.
const COMPOSEES = /[\u1100-\u11ff\u2e80-\u2fdf\u3040-\u30ff\u3100-\u318f\u31a0-\u31bf\u31f0-\u31ff\u3400-\u4dbf\u4e00-\u9fff\ua960-\ua97f\uac00-\ud7ff\uf900-\ufaff\uff66-\uffdc]/;

const decoupeur = typeof Intl !== 'undefined' && Intl.Segmenter ? new Intl.Segmenter(undefined, { granularity: 'grapheme' }) : null;
const nbLettres = (t) => (decoupeur ? [...decoupeur.segment(t)].length : [...t].length);

// Ce qu'il faut faire sur le PC pour passer de `avant` à `apres` (champs complets, garde comprise).
export function difference(avant, apres) {
  let p = 0;
  while (p < avant.length && p < apres.length && avant[p] === apres[p]) p++;
  if (p > 0 && /[\ud800-\udbff]/.test(avant[p - 1])) p--;    // ne pas couper un emoji en deux
  const debutTexte = avant.length - avant.replace(/^\u200b+/, '').length;
  const efface = avant.slice(Math.max(p, debutTexte));
  // Effacer dans la garde : un seul Retour arrière, même si le clavier en a pris plusieurs d'un coup (appui long).
  const effacer = nbLettres(efface) + (p < debutTexte && apres.length < avant.length ? (efface ? 0 : 1) : 0);
  return { effacer, ajouter: apres.slice(p).replace(/\u200b/g, '') };
}

export function installerClavier({ champ, envoyerTexte, appuyer, combinaison }) {
  let recu = GARDE;          // le contenu du champ que le PC a déjà
  let compose = false;
  let minuteur = 0;
  let ignorer = false;       // champ remis à zéro par nous : le clavier peut encore finir l'ancienne composition

  function vider() {
    if (minuteur) clearTimeout(minuteur);
    minuteur = 0;
    champ.value = GARDE;
    champ.setSelectionRange?.(GARDE.length, GARDE.length);
    recu = GARDE;
  }

  function transmettre(enCours) {
    const valeur = champ.value;
    if (valeur === recu) return;
    const { effacer, ajouter } = difference(recu, valeur);
    if (enCours && COMPOSEES.test(ajouter)) return;          // attendre le mot choisi
    // Ctrl, Alt… armés dans la barre : la lettre est un raccourci, pas du texte.
    if (!effacer && combinaison(ajouter)) {
      vider();
      ignorer = enCours;
      return;
    }
    for (let i = 0; i < effacer; i++) appuyer('Backspace');
    ajouter.split('\n').forEach((ligne, i) => {
      if (i) appuyer('Enter');
      if (ligne) envoyerTexte(ligne);
    });
    recu = valeur;
    if (enCours) return;
    const garde = valeur.length - valeur.replace(/^\u200b+/, '').length;
    if (ajouter.includes('\n') || garde < GARDE.length || valeur.length > LONGUEUR_MAX) vider();
  }

  champ.addEventListener('compositionstart', () => {
    compose = true;
    ignorer = false;
  });
  champ.addEventListener('input', (event) => {
    if (ignorer) {
      if (event.isComposing || /Composition/.test(event.inputType || '')) return vider();
      ignorer = false;
    }
    transmettre(Boolean(event.isComposing ?? compose));
  });
  champ.addEventListener('compositionend', () => {
    compose = false;
    if (ignorer) return vider();
    // Certains navigateurs posent la valeur finale juste après l'événement.
    if (minuteur) clearTimeout(minuteur);
    minuteur = setTimeout(() => {
      minuteur = 0;
      if (ignorer) vider();
      else if (!compose) transmettre(false);
    }, 0);
  });

  // Le curseur du PC a pu bouger (clic, flèches, autre fenêtre) : le texte du champ ne décrit plus ce qui le précède.
  function oublier() {
    ignorer = compose;
    vider();
  }

  return {
    oublier,
    ouvrir() {
      ignorer = false;
      compose = false;
      vider();
    },
  };
}

// Même contrat qu'installSoftKeyboard de TailRemote (input-soft-keyboard.js), que cette fonction remplace.
export function installerClavierTactile({
  stage, softKeyboard, latched, modifiers, send, transmit, emitKey, enqueue, paste, keyTap,
  clearLatched, consumeLatched, releaseLatchedCodes, onBeforePaste, onRemoteClipboardAction, getHost,
}) {
  function combinaison(value) {
    if (!latched.size) return false;
    if (!/^[a-z\d]$/i.test(value)) {
      clearLatched?.();
      return false;
    }
    const code = /[a-z]/i.test(value) ? 'Key' + value.toUpperCase() : 'Digit' + value;
    const mods = modifiers();
    const pressePapiers = isClipboardShortcut(code, mods);
    if (pressePapiers === 'paste' && onBeforePaste) {
      const consumed = consumeLatched ? consumeLatched() : [];
      const emit = emitKey || ((action, kcode, flags) => transmit({ type: 'key', action, code: kcode, modifiers: flags, repeat: false }));
      const relacher = () => { if (consumed.length) releaseLatchedCodes?.(consumed, emit); };
      paste(
        () => {
          emit('down', code, mods);
          emit('up', code, mods);
          relacher();
        },
        undefined,
        relacher,
      );
      return true;
    }
    if (pressePapiers === 'copy' && onRemoteClipboardAction) enqueue(() => onRemoteClipboardAction());
    // « KeyA » est une place sur un clavier américain : sur un PC en AZERTY, Ctrl+A devenait Ctrl+Q, et Ctrl+Z Ctrl+W.
    // L'hôte Linux cherche lui-même la touche qui porte cette lettre.
    if (getHost?.()?.platform === 'linux' && code.startsWith('Key')) {
      send({ type: 'lettre', text: value.toLowerCase() });
      clearLatched?.();
    } else {
      keyTap(code);
    }
    return true;
  }
  const clavier = installerClavier({
    champ: softKeyboard,
    envoyerTexte: (text) => send({ type: 'text', text }),
    appuyer: keyTap,
    combinaison,
  });
  const cancelSoftKeyboard = () => clavier.oublier();
  document.addEventListener?.('touchstart', (event) => {
    if (event.target !== softKeyboard) clavier.oublier();
  }, { capture: true, passive: true });
  softKeyboard.addEventListener('blur', cancelSoftKeyboard);

  return {
    cancelSoftKeyboard,
    openSoftKeyboard() {
      clavier.ouvrir();
      softKeyboard.focus({ preventScroll: true });
    },
    closeSoftKeyboard() {
      if (document.activeElement !== softKeyboard) return;
      softKeyboard.blur?.();
      stage.focus({ preventScroll: true });
    },
    isSoftKeyboardOpen: () => document.activeElement === softKeyboard,
  };
}
