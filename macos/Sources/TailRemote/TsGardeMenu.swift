import AppKit

/// TailscaleConnect : la liste des appareils et l'historique dans le menu de l'icône.
@MainActor
final class GardeMenu: NSObject {
    private let garde: Garde
    private let couper: () -> Void
    private(set) var appareils = NSMenu(), historique = NSMenu()
    private var liste: [[String: Any]] = []

    init(garde: Garde, couper: @escaping () -> Void) {
        self.garde = garde
        self.couper = couper
        super.init()
    }

    /// Ajoute « Appareils », « Historique » et « Tout couper », puis les met à jour quand Tailscale a répondu.
    func ajouter(a menu: NSMenu) {
        appareils = NSMenu()      // neufs à chaque ouverture : un sous-menu n'a qu'un parent
        historique = NSMenu()
        for (titre, sous) in [(TsLangue.t("Devices", "Appareils"), appareils), (TsLangue.t("History", "Historique"), historique)] {
            sous.autoenablesItems = false
            let item = NSMenuItem(title: titre, action: nil, keyEquivalent: "")
            item.submenu = sous
            menu.addItem(item)
        }
        let c = NSMenuItem(title: TsLangue.t("Disconnect everyone", "Tout couper"), action: #selector(toutCouper), keyEquivalent: "")
        c.target = self
        menu.addItem(c)
        menu.addItem(.separator())
        remplir()
        Task { @MainActor in await self.relire() }
    }

    func relire() async {
        liste = await garde.liste()["appareils"] as? [[String: Any]] ?? []
        remplir()
    }

    private func remplir() {
        appareils.removeAllItems()
        historique.removeAllItems()
        let nouveaux = NSMenu()
        nouveaux.autoenablesItems = false
        for a in liste {
            guard let nom = a["nom"] as? String, !nom.isEmpty else { continue }
            let ok = a["autorise"] as? Bool ?? false, controle = a["controle"] as? Bool ?? false, toujours = a["sans_demander"] as? Bool ?? false
            let choix = NSMenu()
            choix.autoenablesItems = false
            choix.addItem(entree(TsLangue.t("Sees and controls this Mac", "Voit et contrôle ce Mac"), nom, "autoriser", coche: ok && controle))
            choix.addItem(entree(TsLangue.t("Watches only", "Regarde seulement"), nom, "regarder", coche: ok && !controle))
            var titre = nom
            if ok {
                if !nom.lowercased().hasPrefix("lan-") {
                    choix.addItem(.separator())
                    choix.addItem(entree(TsLangue.t("Always accept, without asking", "Toujours accepter, sans demander"), nom, toujours ? "demander" : "toujours", coche: toujours))
                }
                choix.addItem(.separator())
                choix.addItem(entree(TsLangue.t("Remove from the list", "Retirer de la liste"), nom, "retirer"))
                titre += (controle ? TsLangue.t("  :  sees and controls", "  :  voit et contrôle") : TsLangue.t("  :  watches only", "  :  regarde seulement"))
                    + (toujours ? TsLangue.t(", without asking", ", sans demander") : "")
            } else if !(a["en_ligne"] as? Bool ?? false) {
                titre += TsLangue.t("  (offline)", "  (hors ligne)")
            }
            let item = NSMenuItem(title: titre, action: nil, keyEquivalent: "")
            item.submenu = choix
            (ok ? appareils : nouveaux).addItem(item)
        }
        if appareils.items.isEmpty { appareils.addItem(texte(TsLangue.t("No device allowed yet", "Aucun appareil autorisé"))) }
        appareils.addItem(.separator())
        if nouveaux.items.isEmpty { nouveaux.addItem(texte(TsLangue.t("No other device found. Is Tailscale connected?", "Aucun autre appareil trouvé. Tailscale est-il connecté ?"))) }
        let ajout = NSMenuItem(title: TsLangue.t("Allow a device", "Autoriser un appareil"), action: nil, keyEquivalent: "")
        ajout.submenu = nouveaux
        appareils.addItem(ajout)

        for e in (garde.historique(max: 15)["evenements"] as? [[String: Any]] ?? []) {
            guard let quand = e["quand"] as? String, let date = TsLangue.date(quand) else { continue }
            historique.addItem(texte(date + "   " + (e["appareil"] as? String ?? "") + TsLangue.t(": ", " : ") + (e["texte"] as? String ?? "")
                + ((e["en_cours"] as? Bool ?? false) ? TsLangue.t(", right now", ", en ce moment") : "")))
        }
        if historique.items.isEmpty { historique.addItem(texte(TsLangue.t("Nothing yet", "Rien pour l'instant"))) }
    }

    private func texte(_ t: String) -> NSMenuItem {
        let i = NSMenuItem(title: String(t.prefix(100)), action: nil, keyEquivalent: "")
        i.isEnabled = false
        return i
    }

    private func entree(_ titre: String, _ nom: String, _ action: String, coche: Bool = false) -> NSMenuItem {
        let i = NSMenuItem(title: titre, action: #selector(choisir(_:)), keyEquivalent: "")
        i.target = self
        i.representedObject = [nom, action]
        i.state = coche ? .on : .off
        return i
    }

    @objc private func toutCouper() { couper() }

    @objc private func choisir(_ item: NSMenuItem) {
        guard let c = item.representedObject as? [String], c.count == 2 else { return }
        Task { @MainActor in
            let r = await garde.changer(nom: c[0], action: c[1])
            await relire()
            guard !r.fait else { return }
            let alerte = NSAlert()
            alerte.alertStyle = .warning
            alerte.messageText = "TailscaleConnect"
            alerte.informativeText = r.message
            NonModalAlert.present(alerte)
        }
    }
}
