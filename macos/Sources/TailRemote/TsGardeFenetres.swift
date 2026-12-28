import AppKit

/// TailscaleConnect : ce que l'utilisateur voit sur le Mac. La demande d'accès, et un bandeau rouge toujours visible
/// pendant une session, qui coupe tout quand on clique dessus.
@MainActor
enum GardeFenetres {
    private static var panneau: NSPanel?
    private static var couper: (() -> Void)?

    static func demander(
        nom: String, ip: String, controle: Bool,
        attendue: @escaping @Sendable () -> Bool, repondre: @escaping @Sendable (Garde.Reponse?) -> Void
    ) {
        let etiquette = "tailscaleconnect-" + ip
        let alerte = NSAlert()
        alerte.alertStyle = .warning
        alerte.messageText = TsLangue.t("\(nom) is asking for access to this Mac", "\(nom) demande l'accès à ce Mac")
        alerte.informativeText = (controle ? TsLangue.t("It will see and control this Mac.", "Il pourra voir et contrôler ce Mac.")
            : TsLangue.t("It will see this Mac, without controlling it.", "Il pourra voir ce Mac, sans le contrôler.")) + "\n\(ip)"
        // « Refuser » en premier : une touche Entrée tapée au même moment ne doit ouvrir à personne.
        alerte.addButton(withTitle: TsLangue.t("Refuse", "Refuser")).keyEquivalent = "\r"
        alerte.addButton(withTitle: TsLangue.t("Accept", "Accepter")).keyEquivalent = ""
        // Décochée au départ. Pas pour le réseau local : on n'y connaît qu'une adresse.
        if !nom.lowercased().hasPrefix("lan-") {
            alerte.showsSuppressionButton = true
            alerte.suppressionButton?.title = TsLangue.t("Always accept this device, without asking", "Toujours accepter cet appareil, sans demander")
        }
        NonModalAlert.present(alerte, tag: etiquette) { reponse in
            switch reponse {
            case .alertFirstButtonReturn: repondre(.non)
            case .alertSecondButtonReturn: repondre(alerte.suppressionButton?.state == .on ? .toujours : .oui)
            default: repondre(nil)
            }
        }
        Task { @MainActor in
            // 50 s au plus ; tout de suite si on a répondu ailleurs (`tailremote accepter`).
            for _ in 0..<100 where attendue() { try? await Task.sleep(for: .milliseconds(500)) }
            NonModalAlert.fermer(tag: etiquette, si: alerte)
        }
    }

    static func montrer(_ noms: [String], couper action: @escaping () -> Void) {
        panneau?.orderOut(nil)
        panneau = nil
        couper = nil
        guard !noms.isEmpty, let ecran = NSScreen.main else { return }
        couper = action
        let bouton = NSButton(title: "", target: Cible.partagee, action: #selector(Cible.clic))
        bouton.isBordered = false
        bouton.attributedTitle = NSAttributedString(
            string: noms.joined(separator: ", ") + (noms.count > 1 ? TsLangue.t(" are connected to this Mac", " sont connectés à ce Mac") : TsLangue.t(" is connected to this Mac", " est connecté à ce Mac"))
                + TsLangue.t("  ·  click here to disconnect everyone", "  ·  cliquer ici pour tout couper"),
            attributes: [.foregroundColor: NSColor.white, .font: NSFont.systemFont(ofSize: 12, weight: .semibold)]
        )
        let taille = bouton.intrinsicContentSize
        let cadre = NSRect(x: 0, y: 0, width: taille.width + 32, height: taille.height + 12)
        let p = NSPanel(contentRect: cadre, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        p.level = .statusBar
        p.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary]
        p.isReleasedWhenClosed = false
        p.hidesOnDeactivate = false
        p.backgroundColor = NSColor(srgbRed: 0.898, green: 0.282, blue: 0.302, alpha: 1)
        bouton.frame = cadre
        p.contentView = bouton
        p.setFrameOrigin(NSPoint(x: ecran.frame.midX - cadre.width / 2, y: ecran.visibleFrame.maxY - cadre.height))
        p.orderFrontRegardless()
        panneau = p
    }

    private final class Cible: NSObject {
        static let partagee = Cible()
        @MainActor @objc func clic() { GardeFenetres.couper?() }
    }
}
