// TailscaleConnect — le téléphone (ou la tablette) ne se met pas en veille pendant une session.
//
// Tant que la connexion au PC est établie et que la page est visible, on tient un verrou
// d'écran (Screen Wake Lock, page en HTTPS). Le navigateur le relâche tout seul quand la page
// passe en arrière-plan : on le redemande au retour. Dès que la session se ferme, on le rend,
// et le téléphone retrouve sa mise en veille normale.
let verrou = null;
let demandeEnCours = false;

async function prendre() {
  if (verrou || demandeEnCours || !('wakeLock' in navigator)) return;
  if (document.visibilityState !== 'visible') return;
  demandeEnCours = true;
  try {
    verrou = await navigator.wakeLock.request('screen');
    verrou.addEventListener('release', () => { verrou = null; });
  } catch {
    verrou = null;   // refusé (économie de batterie, page pas au premier plan…) : on réessaiera
  } finally {
    demandeEnCours = false;
  }
}

async function rendre() {
  const v = verrou;
  verrou = null;
  try { await v?.release(); } catch {}
}

// `connectee` : la session en cours est-elle établie ? Appelée par app.js, qui seul connaît la session.
export function installerEveil(connectee) {
  const ajuster = () => {
    if (connectee()) prendre();
    else if (verrou) rendre();
  };
  document.addEventListener('visibilitychange', ajuster);
  setInterval(ajuster, 2000);
}
