/// TailscaleConnect : ce que TailRemote fait d'office et que ce projet ne fait jamais (mêmes choix que
/// shared/tsconnect/tsc_politique.h pour Linux et Windows). Les mises à jour : `AppUpdater.misesAJourDeTailRemote`.
enum Politique {
    /// Annoncer le nom du Mac et son adresse à tout le réseau local (Bonjour, TailRemote 2.4).
    static let annoncerSurLeReseau = false
    /// Ouvrir le mode réseau local quand Tailscale n'est pas installé (TailRemote 2.4).
    static let reseauLocalDOffice = false
}
