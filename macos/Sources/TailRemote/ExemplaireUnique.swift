import Foundation

/// TailscaleConnect : un seul hôte à la fois par compte. Le verrou est rendu par le système à la fin du programme, même tué.
enum ExemplaireUnique {
    /// Faux si un autre exemplaire tourne encore après `attente` (le temps qu'un exemplaire qui quitte rende la main).
    static func prendre(
        _ url: URL = LocalKeyStore.defaultURL.deletingLastPathComponent().appendingPathComponent("exemplaire.lock"),
        attente: TimeInterval = 3
    ) -> Bool {
        verrouiller(url, attente: attente) != EWOULDBLOCK
    }

    /// 0 si le verrou est pris. Une autre erreur (dossier illisible) ne doit pas empêcher l'hôte de démarrer.
    static func verrouiller(_ url: URL, attente: TimeInterval) -> Int32 {
        try? FileManager.default.createDirectory(
            at: url.deletingLastPathComponent(), withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700]
        )
        let fin = Date().addingTimeInterval(attente)
        while true {
            // Descripteur gardé ouvert exprès : c'est lui qui tient le verrou.
            if Darwin.open(url.path, O_CREAT | O_RDWR | O_EXLOCK | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC, 0o600) >= 0 { return 0 }
            let erreur = errno
            if erreur == EINTR { continue }
            guard erreur == EWOULDBLOCK, Date() < fin else { return erreur }
            usleep(100_000)
        }
    }
}
