import AppKit
import Foundation
import XCTest
@testable import TailRemote

extension Garde {
    /// Pour les tests d'origine, qui ne portent pas sur la garde : l'appareil est sur la liste, sans accord à donner.
    static func pourEssais() -> Garde {
        let locales = (["127.0.0.1"] + DirectNetwork.interfaces().map(\.address))
            .map { "\"lan-\($0.replacingOccurrences(of: ".", with: "-"))\":{}" }.joined(separator: ",")
        return Garde(
            reglages: "{\"appareils\":{\"essai\":{},\(locales)},\"accord_sur_le_pc\":false,\"reseau_local\":true}",
            identifier: { _ in Identite(nom: "essai.exemple.ts.net", id: "nESSAI") }
        )
    }
}

/// TailscaleConnect : la garde sur le serveur macOS réel, avec un tailnet inventé.
final class GardeTests: XCTestCase {
    private var dossier: URL!
    private var web: URL!
    private var garde: Garde!
    private var serveur: HostHTTPServer!
    private var tache: Task<Void, Error>!
    private var port: UInt16 = 0
    private let origine = "https://atelier.exemple.ts.net:7443"

    private static let tailnet: [String: Garde.Identite] = [
        "100.64.0.9": .init(nom: "telephone.exemple.ts.net.", id: "nTEL"),
        "100.64.0.10": .init(nom: "tablette.exemple.ts.net.", id: "nTAB"),
        "100.64.0.11": .init(nom: "nas.exemple.ts.net.", id: "nNAS"),
        "100.64.0.12": .init(nom: "telephone.exemple.ts.net.", id: "nFAUX"),
    ]
    private static let reglages = #"{"appareils":{"telephone":{"controle":true},"tablette":{"controle":false}}}"#

    override func setUp() async throws {
        dossier = FileManager.default.temporaryDirectory.appendingPathComponent("tsconnect-\(UUID())")
        web = dossier.appendingPathComponent("Web")
        try FileManager.default.createDirectory(at: web, withIntermediateDirectories: true)
        try Data("<!doctype html><title>page privee</title>".utf8).write(to: web.appendingPathComponent("index.html"))
        try Data("// code".utf8).write(to: web.appendingPathComponent("app.js"))
        try Data(Self.reglages.utf8).write(to: dossier.appendingPathComponent("garde.json"))
        try await lancer()
    }

    private func lancer(demander: Garde.Demander? = nil) async throws {
        garde = Garde(dossier: dossier, identifier: { Self.tailnet[$0] }, demander: demander, tailnet: {
            Self.tailnet.map { .init(dns: $1.nom, id: $1.id, os: "linux", ip: $0, enLigne: true) }
        })
        serveur = HostHTTPServer(
            webRoot: web, port: 0, garde: garde,
            handler: { try .json(["chemin": $0.path, "local": $0.local]) },
            createUpload: { _, _, _, _, _, _ in throw PlatformError("envoi atteint", status: 418) },
            downloadLookup: { _ in nil },
            tailscaleProxyVerifier: { _, _, _ in true }
        )
        let s = serveur!
        tache = Task { try await s.run() }
        try await s.waitUntilListening()
        await s.setRemoteURL(URL(string: origine))
        let p = await s.listeningPort
        port = try XCTUnwrap(p)
    }

    private func fermer() async {
        await serveur.stop()
        tache.cancel()
        _ = await tache.result
    }

    override func tearDown() async throws {
        await fermer()
        try? FileManager.default.removeItem(at: dossier)
    }

    private func distant(_ ip: String, _ chemin: String = "/", _ methode: String = "GET") async throws -> (Int, String) {
        let port = self.port, origine = self.origine
        return try await Task.detached {
            let client = try TCPClient(port: port)
            var entetes = "Host: atelier.exemple.ts.net:7443\r\nX-Forwarded-For: \(ip)\r\nContent-Length: 0\r\n"
            if methode != "GET" { entetes += "Origin: \(origine)\r\n" }
            try client.write("\(methode) \(chemin) HTTP/1.1\r\n\(entetes)\r\n")
            let r = try client.response()
            return (r.status, String(decoding: r.body, as: UTF8.self))
        }.value
    }

    private func attendre(_ nom: String) async throws {
        for _ in 0..<100 {
            let vus = garde.etat()["vus"] as? [[String: Any]] ?? []
            if vus.contains(where: { $0["nom"] as? String == nom && $0["etat"] as? String == "en_attente" }) { return }
            try await Task.sleep(for: .milliseconds(30))
        }
        XCTFail("aucune demande en attente pour \(nom)")
    }

    private func accepter(_ ip: String, _ nom: String) async throws {
        async let page = distant(ip)
        try await attendre(nom)
        // Le serveur répond aux autres pendant qu'une demande attend.
        let autre = try await distant("100.64.0.11")
        XCTAssertEqual(autre.0, 403)
        XCTAssertEqual(garde.decider(nom: nom, accepter: true), 1)
        let r = try await page
        XCTAssertEqual(r.0, 200)
        XCTAssertTrue(r.1.contains("page privee"))
    }

    func testHorsListe() async throws {
        for chemin in ["/", "/app.js", "/api/status", "/api/files/download?token=x"] {
            let r = try await distant("100.64.0.11", chemin)
            XCTAssertEqual(r.0, 403, chemin)
            XCTAssertFalse(r.1.contains("page privee"))
        }
        let envoi = try await distant("100.64.0.11", "/api/files/upload", "POST")
        XCTAssertEqual(envoi.0, 403)
        let inconnu = try await distant("100.64.0.99")
        XCTAssertEqual(inconnu.0, 403)
        let journal = try String(contentsOf: dossier.appendingPathComponent("journal.jsonl"), encoding: .utf8)
        XCTAssertTrue(journal.contains(#""evenement":"refuse_inconnu","appareil":"nas""#))
    }

    func testAccordPuisCoupure() async throws {
        let code = try await distant("100.64.0.9", "/app.js")
        XCTAssertEqual(code.0, 200)
        XCTAssertEqual(garde.decider(nom: "telephone", accepter: true), 0)
        try await accepter("100.64.0.9", "telephone")
        let envoi = try await distant("100.64.0.9", "/api/files/upload", "POST")
        XCTAssertEqual(envoi.0, 418)
        garde.couper(sessionsFermees: 0)
        let apres = try await distant("100.64.0.9")
        XCTAssertEqual(apres.0, 403)
    }

    func testRefuserPendantUneSession() async throws {
        try await accepter("100.64.0.9", "telephone")
        XCTAssertEqual(garde.aFermer(["100.64.0.9", "127.0.0.1"]), [])
        XCTAssertEqual(garde.decider(nom: "telephone", accepter: false), 1)
        XCTAssertEqual(garde.aFermer(["100.64.0.9", "100.64.0.9", "127.0.0.1"]), ["100.64.0.9"])
        let journal = try String(contentsOf: dossier.appendingPathComponent("journal.jsonl"), encoding: .utf8)
        XCTAssertTrue(journal.contains(#""evenement":"session_arretee","appareil":"telephone""#))
    }

    func testAccepterPourRegarder() async throws {
        async let page = distant("100.64.0.9", "/api/status")
        try await attendre("telephone")
        XCTAssertEqual(garde.decider(nom: "telephone", accepter: true, minutes: 15, regarder: true), 1)
        let r = try await page
        XCTAssertEqual(r.0, 200)
        let envoi = try await distant("100.64.0.9", "/api/files/upload", "POST")
        XCTAssertEqual(envoi.0, 403)
        XCTAssertTrue(garde.regarderSeulement("100.64.0.9"))
        let vu = (garde.etat()["vus"] as? [[String: Any]])?.first { $0["ip"] as? String == "100.64.0.9" }
        XCTAssertEqual(vu?["limite"] as? Bool, true)
        XCTAssertLessThanOrEqual(vu?["reste_s"] as? Int ?? 9999, 900)
    }

    /// « Regarder » répond aussi à la requête qui attendait : une écriture ne passe pas, une lecture oui.
    func testRegarderJugeLaRequeteEnAttente() async throws {
        async let ecriture = distant("100.64.0.9", "/api/clipboard", "POST")
        async let copie = distant("100.64.0.9", "/api/clipboard")
        async let lecture = distant("100.64.0.9", "/api/status")
        try await attendre("telephone")
        try await Task.sleep(for: .milliseconds(300))
        XCTAssertEqual(garde.decider(nom: "telephone", accepter: true, regarder: true), 1)
        let (e, c, l) = try await (ecriture, copie, lecture)
        XCTAssertEqual(e.0, 403, e.1)
        XCTAssertEqual(c.0, 403, c.1)
        XCTAssertEqual(l.0, 200, l.1)
    }

    func testListe() async throws {
        let ferme = try await distant("100.64.0.11")
        XCTAssertEqual(ferme.0, 403)
        // Ajouté pour regarder, puis toujours accepté : il entre sans rien demander, et sans rien toucher.
        for action in ["regarder", "toujours"] {
            let r = await garde.changer(nom: "nas", action: action)
            XCTAssertTrue(r.fait, r.message)
        }
        let ouvert = try await distant("100.64.0.11"), copie = try await distant("100.64.0.11", "/api/clipboard")
        XCTAssertEqual(ouvert.0, 200)
        XCTAssertEqual(copie.0, 403)
        let nas = (await garde.liste()["appareils"] as? [[String: Any]])?.first { $0["nom"] as? String == "nas" }
        XCTAssertEqual(nas?["sans_demander"] as? Bool, true)
        XCTAssertEqual(nas?["controle"] as? Bool, false)
        let retire = await garde.changer(nom: "nas", action: "retirer")
        XCTAssertTrue(retire.fait)
        let apres = try await distant("100.64.0.11")
        XCTAssertEqual(apres.0, 403)
        // Refus : rien n'est écrit.
        let url = dossier.appendingPathComponent("garde.json"), avant = try String(contentsOf: url, encoding: .utf8)
        for (nom, action) in [("inconnu", "autoriser"), ("nas", "toujours"), ("nas", "tout"), ("a\"b", "autoriser"), ("", "retirer")] {
            let r = await garde.changer(nom: nom, action: action)
            XCTAssertFalse(r.fait, nom + " " + action)
            XCTAssertFalse(r.message.isEmpty)
        }
        XCTAssertEqual(try String(contentsOf: url, encoding: .utf8), avant)
        let textes = (garde.historique(max: 40)["evenements"] as? [[String: Any]] ?? []).compactMap { $0["texte"] as? String }
        XCTAssertTrue(textes.contains("removed from the list") && textes.contains("gets in without asking"), "\(textes)")
    }

    func testFenetre() async throws {
        await fermer()
        try await lancer(demander: { _, _, controle, repondre, _ in repondre(controle ? .oui : .non) })
        let oui = try await distant("100.64.0.9")
        XCTAssertEqual(oui.0, 200)
        let non = try await distant("100.64.0.10")
        XCTAssertEqual(non.0, 403)
    }

    func testNomVoleMemeApresRelance() async throws {
        TsLangue.choisir("en")
        try await accepter("100.64.0.9", "telephone")
        var faux = try await distant("100.64.0.12")
        XCTAssertEqual(faux.0, 403)
        await fermer()
        try await lancer()
        faux = try await distant("100.64.0.12")
        XCTAssertEqual(faux.0, 403)
        XCTAssertTrue(faux.1.contains("the name of an allowed device, but it is not that device"), faux.1)
    }

    func testRegarderSeulement() async throws {
        try await accepter("100.64.0.10", "tablette")
        let etat = try await distant("100.64.0.10", "/api/status")
        XCTAssertEqual(etat.0, 200)
        for (m, c) in [("GET", "/api/clipboard"), ("POST", "/api/clipboard"), ("POST", "/api/files/upload"), ("POST", "/api/displays"),
                       ("POST", "/api/wake"), ("GET", "/api/drop-target"), ("GET", "/api/files/download?token=x")] {
            let r = try await distant("100.64.0.10", c, m)
            XCTAssertEqual(r.0, 403, "\(m) \(c)")
        }
        XCTAssertTrue(garde.regarderSeulement("100.64.0.10"))
        XCTAssertTrue(garde.regarderSeulement("100.64.0.11"))
        XCTAssertTrue(garde.regarderSeulement(nil))
    }

    func testReserveAuMac() async throws {
        try await accepter("100.64.0.9", "telephone")
        for (m, c) in [("POST", "/api/update/install"), ("POST", "/api/update/check"), ("POST", "/api/direct"),
                       ("GET", "/api/tailscaleconnect/etat"), ("POST", "/api/tailscaleconnect/decision")] {
            let r = try await distant("100.64.0.9", c, m)
            XCTAssertEqual(r.0, 403, "\(m) \(c)")
        }
    }

    func testLanguesServiesParCeMac() async throws {
        let langues = web.appendingPathComponent("i18n")
        try FileManager.default.createDirectory(at: langues, withIntermediateDirectories: true)
        try Data(#"{"a":"b"}"#.utf8).write(to: langues.appendingPathComponent("fr.json"))
        try Data("prive".utf8).write(to: dossier.appendingPathComponent("prive.json"))
        try await accepter("100.64.0.9", "telephone")
        let r = try await distant("100.64.0.9", "/i18n/fr.json?v=1")
        XCTAssertEqual(r.0, 200)
        XCTAssertEqual(r.1, #"{"a":"b"}"#)
        for chemin in ["/i18n/../../prive.json", "/i18n/prive.json", "/i18n/%2e%2e/prive.json", "/garde.json"] {
            let refus = try await distant("100.64.0.9", chemin)
            XCTAssertEqual(refus.0, 404, chemin)
        }
    }

    /// Un mot sans traduction revient intact. Longs : Swift les range ailleurs que les mots courts, et les libère aussitôt.
    func testMotsSansTraduction() {
        defer { TsLangue.choisir("en") }
        let long = "un-nom-d-appareil-bien-plus-long-que-quinze-octets"
        for langue in ["en", "fr"] {
            TsLangue.choisir(langue)
            for i in 0..<200 {
                for mot in ["start", "status", "--json", "15", "", long + "\(i)"] { XCTAssertEqual(TsLangue.arguments(["tsc", mot]), ["tsc", mot]) }
                let args = ["tsc", "start", "x", "status", "--json", "15", "", long + "\(i)"]
                XCTAssertEqual(TsLangue.arguments(args), args)
                XCTAssertEqual(TsLangue.etat(long + "\(i)"), long + "\(i)")
                XCTAssertEqual(TsLangue.commande("start"), "start")
            }
            XCTAssertEqual(TsLangue.arguments(["tsc", "accept", "pixel", "--minutes", "15"]), ["tsc", "accepter", "pixel", "--duree", "15"])
            XCTAssertEqual(TsLangue.date("2026-12-24T21:04:00+0100"), langue == "fr" ? "24/12 21:04" : "Dec 24 21:04")
            XCTAssertNil(TsLangue.date("pas une date"))
        }
    }

    func testReseauLocalFerme() async throws {
        try await serveur.configureDirect(DirectNetworkConfig(enabled: true, port: 28471, token: "jeton-d-essai"))
        for chemin in ["/", "/T/jeton-d-essai", "/?token=jeton-d-essai", "/app.js", "/api/status"] {
            let client = try TCPClient(port: 28471)
            try client.write("GET \(chemin) HTTP/1.1\r\nHost: 127.0.0.1:28471\r\nContent-Length: 0\r\n\r\n")
            XCTAssertEqual(try client.response().status, 403, chemin)
        }
    }

    func testSansReglagesPersonne() async throws {
        let vide = Garde(identifier: { Self.tailnet[$0] })
        let r = await vide.filtrer(ip: "100.64.0.9", reseauLocal: false, methode: "GET", chemin: "/")
        XCTAssertEqual(r?.statut, 403)
        XCTAssertFalse(vide.reseauLocal)
    }

    @MainActor
    func testMisesAJourCoupees() async {
        let u = AppUpdater()
        let appel = expectation(description: "réponse sans réseau")
        u.checkForUpdates(manual: true, showAlerts: false) { erreur in
            XCTAssertNil(erreur)
            appel.fulfill()
        }
        await fulfillment(of: [appel], timeout: 1)
        XCTAssertFalse(u.installAvailableForRemote())
        XCTAssertNil(u.availableRelease)
    }
}

/// TailscaleConnect : un second exemplaire de l'app ne dérange pas celui qui tourne.
final class SecondExemplaireTests: XCTestCase {
    private var dossier: URL!
    override func setUpWithError() throws {
        dossier = FileManager.default.temporaryDirectory.appendingPathComponent("tsconnect-\(UUID())")
        try FileManager.default.createDirectory(at: dossier, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
    }
    override func tearDown() { try? FileManager.default.removeItem(at: dossier) }

    private func serveur(port: UInt16) -> HostHTTPServer {
        HostHTTPServer(
            webRoot: dossier, port: port, garde: .pourEssais(), handler: { _ in try .json([:]) },
            createUpload: { _, _, _, _, _, _ in throw PlatformError("inutile") }, downloadLookup: { _ in nil },
            localKeyURL: dossier.appendingPathComponent("local.key")
        )
    }

    func testCleLocaleGardee() async throws {
        let premier = serveur(port: 0)
        let tache = Task { try await premier.run() }
        try await premier.waitUntilListening()
        let ecoute = await premier.listeningPort
        let port = try XCTUnwrap(ecoute)
        let cle = dossier.appendingPathComponent("local.key")
        XCTAssertEqual(LocalKeyStore.read(from: cle), premier.localKey)

        let second = serveur(port: port)
        do { try await second.run(); XCTFail("le port est pris") } catch {}
        await second.stop()
        XCTAssertEqual(LocalKeyStore.read(from: cle), premier.localKey, "la clé du premier doit rester")

        await premier.stop()
        _ = await tache.result
        XCTAssertNil(LocalKeyStore.read(from: cle))
    }

    func testVerrou() throws {
        let verrou = dossier.appendingPathComponent("exemplaire.lock")
        XCTAssertTrue(ExemplaireUnique.prendre(verrou, attente: 0))
        XCTAssertFalse(ExemplaireUnique.prendre(verrou, attente: 0.2))
        // Dossier impossible : l'hôte démarre quand même.
        XCTAssertTrue(ExemplaireUnique.prendre(URL(fileURLWithPath: "/dev/null/x/exemplaire.lock"), attente: 0))
    }
}

/// TailscaleConnect : la demande et le bandeau rouge, affichés pour de vrai sur la machine d'essai.
@MainActor
final class GardeFenetresTests: XCTestCase {
    private final class Reponses: @unchecked Sendable { var liste: [Garde.Reponse?] = [] }

    /// Dessin de la fenêtre, gardé par la CI pour être regardé (TSC_IMAGES).
    private func garderImage(_ fenetre: NSWindow, _ nom: String) throws {
        guard let dossier = ProcessInfo.processInfo.environment["TSC_IMAGES"] else { return }
        let vue = try XCTUnwrap(fenetre.contentView?.superview ?? fenetre.contentView)
        let image = try XCTUnwrap(vue.bitmapImageRepForCachingDisplay(in: vue.bounds))
        vue.cacheDisplay(in: vue.bounds, to: image)
        try FileManager.default.createDirectory(atPath: dossier, withIntermediateDirectories: true)
        try XCTUnwrap(image.representation(using: .png, properties: [:])).write(to: URL(fileURLWithPath: dossier + "/" + nom))
    }

    func testDemande() throws {
        TsLangue.choisir("en")
        try demande(boutons: ["Refuse", "Accept"], image: "request")
    }

    func testDemandeEnFrancais() throws {
        TsLangue.choisir("fr")
        defer { TsLangue.choisir("en") }
        try demande(boutons: ["Refuser", "Accepter"], image: "demande")
    }

    private func demande(boutons: [String], image: String) throws {
        _ = NSApplication.shared
        let recu = Reponses()
        for (bouton, coche, attendu) in [(0, false, Garde.Reponse.non), (1, false, .oui), (0, true, .non), (1, true, .toujours)] {
            GardeFenetres.demander(nom: "telephone", ip: "100.64.0.9", controle: true, attendue: { true }) { recu.liste.append($0) }
            let alerte = try XCTUnwrap(NonModalAlert.activeAlert(tag: "tailscaleconnect-100.64.0.9"))
            XCTAssertTrue(alerte.window.isVisible)
            XCTAssertGreaterThanOrEqual(alerte.window.level.rawValue, NSWindow.Level.floating.rawValue)
            XCTAssertEqual(alerte.buttons.map(\.title), boutons)
            XCTAssertEqual(alerte.buttons.map(\.keyEquivalent), ["\r", ""], "Entrée doit refuser")
            XCTAssertEqual(alerte.suppressionButton?.state, .off, "jamais « toujours » sans l'avoir coché")
            alerte.suppressionButton?.state = coche ? .on : .off
            try garderImage(alerte.window, image + (coche ? "-toujours.png" : ".png"))
            XCTAssertTrue(NonModalAlert.clickButton(tag: "tailscaleconnect-100.64.0.9", index: bouton))
            XCTAssertEqual(recu.liste.last, .some(.some(attendu)))
            XCTAssertFalse(alerte.window.isVisible)
        }
    }

    func testDemandeDuReseauLocal() throws {
        _ = NSApplication.shared
        let recu = Reponses()
        GardeFenetres.demander(nom: "lan-192-0-2-7", ip: "192.0.2.7", controle: true, attendue: { true }) { recu.liste.append($0) }
        let alerte = try XCTUnwrap(NonModalAlert.activeAlert(tag: "tailscaleconnect-192.0.2.7"))
        XCTAssertFalse(alerte.showsSuppressionButton)
        XCTAssertTrue(NonModalAlert.clickButton(tag: "tailscaleconnect-192.0.2.7", index: 0))
    }

    /// Le menu de l'icône : ce qu'il montre, et ce que fait chaque entrée.
    func testMenu() async throws {
        TsLangue.choisir("en")
        try await menuDeLIcone([
            "Appareils": "Devices", "Historique": "History", "Tout couper": "Disconnect everyone", "Autoriser": "Allow",
            "Regarde seulement": "Watches only", "Toujours accepter": "Always accept", "Voit et contrôle": "Sees and controls", "Retirer": "Remove",
            "regarde seulement": "watches only", "sans demander": "without asking", "entre sans demander": "gets in without asking",
            "Aucun appareil autorisé": "No device allowed yet",
        ])
    }

    func testMenuEnFrancais() async throws {
        TsLangue.choisir("fr")
        defer { TsLangue.choisir("en") }
        try await menuDeLIcone([:])
    }

    /// `mots` : ce que dit le menu à la place du français.
    private func menuDeLIcone(_ mots: [String: String]) async throws {
        func dit(_ francais: String) -> String { mots[francais] ?? francais }
        let dossier = FileManager.default.temporaryDirectory.appendingPathComponent("tsconnect-menu-\(UUID())")
        defer { try? FileManager.default.removeItem(at: dossier) }
        let garde = Garde(dossier: dossier, tailnet: {
            [.init(dns: "nas.exemple.ts.net.", id: "nNAS", os: "linux", ip: "100.64.0.11", enLigne: true)]
        })
        var coupures = 0
        let menu = GardeMenu(garde: garde, couper: { coupures += 1 }), barre = NSMenu()
        func entree(_ m: NSMenu, _ titre: String) throws -> NSMenuItem { try XCTUnwrap(m.items.first { $0.title.hasPrefix(titre) }, titre) }
        func cliquer(_ m: NSMenu, _ titre: String) throws {
            let i = m.items.firstIndex(of: try entree(m, titre))
            m.performActionForItem(at: try XCTUnwrap(i))
        }
        func attendre(_ quoi: String, _ f: () -> Bool) async throws {
            for _ in 0..<100 where !f() { try await Task.sleep(for: .milliseconds(20)) }
            XCTAssertTrue(f(), quoi)
        }
        for _ in 0..<2 {      // rouvert : toujours une seule fois chaque entrée
            barre.removeAllItems()
            menu.ajouter(a: barre)
        }
        XCTAssertEqual(barre.items.map(\.title), [dit("Appareils"), dit("Historique"), dit("Tout couper"), ""])
        await menu.relire()
        let ajout = try XCTUnwrap(try entree(menu.appareils, dit("Autoriser")).submenu)
        try cliquer(try XCTUnwrap(try entree(ajout, "nas").submenu), dit("Regarde seulement"))
        try await attendre("ajouté") { menu.appareils.items.first?.title == "nas  :  " + dit("regarde seulement") }
        try cliquer(try XCTUnwrap(menu.appareils.items.first?.submenu), dit("Toujours accepter"))
        try await attendre("toujours") { menu.appareils.items.first?.title == "nas  :  " + dit("regarde seulement") + ", " + dit("sans demander") }
        let choix = try XCTUnwrap(menu.appareils.items.first?.submenu)
        XCTAssertEqual(try entree(choix, dit("Toujours accepter")).state, .on)
        XCTAssertEqual(try entree(choix, dit("Regarde seulement")).state, .on)
        XCTAssertEqual(try entree(choix, dit("Voit et contrôle")).state, .off)
        XCTAssertTrue(menu.historique.items.contains { $0.title.contains(dit("entre sans demander")) && !$0.isEnabled })
        try cliquer(choix, dit("Retirer"))
        try await attendre("retiré") { menu.appareils.items.first?.title == dit("Aucun appareil autorisé") }
        try cliquer(barre, dit("Tout couper"))
        XCTAssertEqual(coupures, 1)
    }

    func testReponduParLaCommande() async throws {
        _ = NSApplication.shared
        let recu = Reponses()
        GardeFenetres.demander(nom: "telephone", ip: "100.64.0.10", controle: true, attendue: { false }) { recu.liste.append($0) }
        XCTAssertNotNil(NonModalAlert.activeAlert(tag: "tailscaleconnect-100.64.0.10"))
        for _ in 0..<50 where !recu.liste.contains(where: { $0 == nil }) { try await Task.sleep(for: .milliseconds(50)) }
        XCTAssertNil(NonModalAlert.activeAlert(tag: "tailscaleconnect-100.64.0.10"))
        XCTAssertEqual(recu.liste, [nil])
    }

    func testBandeau() throws {
        TsLangue.choisir("en")
        try bandeauRouge(texte: "click here to disconnect everyone", image: "banner.png")
    }

    func testBandeauEnFrancais() throws {
        TsLangue.choisir("fr")
        defer { TsLangue.choisir("en") }
        try bandeauRouge(texte: "cliquer ici pour tout couper", image: "bandeau.png")
    }

    private func bandeauRouge(texte: String, image: String) throws {
        _ = NSApplication.shared
        func bandeau() -> NSPanel? {
            NSApp.windows.lazy.compactMap { $0 as? NSPanel }.first {
                $0.isVisible && ($0.contentView as? NSButton)?.attributedTitle.string.contains(texte) == true
            }
        }
        var coupures = 0
        GardeFenetres.montrer(["telephone", "tablette"]) { coupures += 1 }
        let panneau = try XCTUnwrap(bandeau())
        XCTAssertGreaterThanOrEqual(panneau.level.rawValue, NSWindow.Level.statusBar.rawValue)
        try garderImage(panneau, image)
        try XCTUnwrap(panneau.contentView as? NSButton).performClick(nil)
        XCTAssertEqual(coupures, 1)
        GardeFenetres.montrer([]) {}
        XCTAssertNil(bandeau())
    }
}
