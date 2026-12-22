// TailscaleConnect : l'écran demandé vient de disparaître (débranché, écran virtuel fermé). L'hôte répond 404 à l'offre.
// Plutôt qu'une erreur, on relit la liste des écrans et on prend celui qui existe. Une seule fois par période, pour ne
// pas tourner en rond si l'hôte n'a vraiment plus d'écran.

const PERIODE_MS = 10000;
const DELAI_MS = 600; // le temps que le système finisse de retirer l'écran

export function creerReprise(recharger, { maintenant = () => performance.now(), attendre = setTimeout } = {}) {
  let derniere = -Infinity;
  return (erreur) => {
    if (erreur?.status !== 404 || maintenant() - derniere < PERIODE_MS) return false;
    derniere = maintenant();
    attendre(recharger, DELAI_MS);
    return true;
  };
}
