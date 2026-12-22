// TailscaleConnect : « regarder seulement », posé dans la page avant son propre code (tsconnect_regarder.c).
// Marche avec n'importe quel hôte, même ancien : tout se passe dans la fenêtre de celui qui regarde.
//  - rien ne part vers l'autre ordinateur : ni souris, ni clavier, ni texte, ni fichier, ni réglage ;
//  - la page ne donne pas son identifiant : l'hôte ferme sinon la session de celui qui travaille dessus.
(() => {
  if (!/^https?:$/.test(location.protocol)) return;

  // Canal de saisie : seulement ce qui fait démarrer l'image.
  const permis = new Set(['video-ready', 'request-keyframe']);
  const envoyer = RTCDataChannel.prototype.send;
  RTCDataChannel.prototype.send = function (donnees) {
    if (typeof donnees === 'string' && permis.has(donnees)) envoyer.call(this, donnees);
  };

  // Requêtes : lire, ouvrir sa propre session, régler ou fermer sa propre session. Tout le reste est refusé ici.
  const session = /^\/api\/sessions\/[^/]+(\/(audio|stream|display))?$/;
  const demander = window.fetch;
  window.fetch = function (entree, options = {}) {
    const requete = typeof Request !== 'undefined' && entree instanceof Request ? entree : null;
    const methode = String(options.method || requete?.method || 'GET').toUpperCase();
    if (methode === 'GET' || methode === 'HEAD') return demander.call(window, entree, options);
    const adresse = new URL(requete ? requete.url : String(entree), location.href);
    if (!requete && adresse.origin === location.origin) {
      if (session.test(adresse.pathname)) return demander.call(window, entree, options);
      if (adresse.pathname === '/api/offer' && typeof options.body === 'string') {
        const { clientId, switchDirection, ...offre } = JSON.parse(options.body);
        return demander.call(window, entree, { ...options, body: JSON.stringify(offre) });
      }
    }
    return Promise.reject(new TypeError('TailscaleConnect : regarder seulement'));
  };
  const ouvrir = XMLHttpRequest.prototype.open;
  XMLHttpRequest.prototype.open = function (methode, ...reste) {
    if (!/^(GET|HEAD)$/i.test(methode)) throw new TypeError('TailscaleConnect : regarder seulement');
    return ouvrir.call(this, methode, ...reste);
  };
  if (navigator.sendBeacon) navigator.sendBeacon = () => false;

  // Quelqu'un vient de prendre la main : l'hôte ferme les autres sessions. On revient regarder, sans le déranger.
  // Seulement dans ce cas : après « Tout couper », insister rouvrirait une demande sur l'autre ordinateur.
  const creer = RTCPeerConnection.prototype.createDataChannel;
  let retour = false;
  RTCPeerConnection.prototype.createDataChannel = function (...reste) {
    const canal = creer.apply(this, reste);
    canal.addEventListener('message', ({ data }) => {
      if (data !== 'session-replaced' || retour) return;
      retour = true;
      setTimeout(() => location.reload(), 3000);
    });
    return canal;
  };

  document.addEventListener('DOMContentLoaded', () => {
    if (!document.querySelector('video')) return;      // page de refus de la garde
    const pastille = document.createElement('div');
    pastille.textContent = 'Regarder seulement';
    pastille.style.cssText = 'position:fixed;left:14px;bottom:14px;z-index:2147483647;pointer-events:none;padding:6px 12px;'
      + 'border-radius:999px;background:rgba(18,17,19,.72);color:#fff;font:600 12px system-ui,sans-serif;opacity:.85';
    document.documentElement.append(pastille);
  });
})();
