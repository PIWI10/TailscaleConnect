import CTsGarde
import Foundation

/// TailscaleConnect : la garde sous macOS. Les décisions sont dans `shared/tsconnect/tsc_garde.c`, les mêmes que sous
/// Linux et Windows. Ici : fichiers, identité Tailscale, attente de l'accord (sans bloquer le serveur) et journal.
final class Garde: @unchecked Sendable {
    struct Identite: Sendable {
        let nom: String
        let id: String
    }
    struct Refus: Sendable {
        let statut: Int
        let message: String
    }
    /// Un appareil du tailnet, pour la liste.
    struct Noeud: Sendable {
        let dns: String
        let id: String
        let os: String
        let ip: String
        let enLigne: Bool
    }
    /// Les appareils du tailnet ; nil si Tailscale ne répond pas.
    typealias Tailnet = @Sendable () async -> [Noeud]?
    typealias Identifier = @Sendable (_ ip: String) async -> Identite?
    enum Reponse: Sendable { case non, oui, toujours }
    /// Affiche la demande ; rappelle avec la réponse, ou nil si elle s'est fermée sans réponse. `attendue` devient faux quand
    /// elle n'a plus d'objet (réponse par la commande, délai, arrêt) : la fenêtre doit alors se fermer.
    typealias Demander = @Sendable (
        _ nom: String, _ ip: String, _ controle: Bool,
        _ repondre: @escaping @Sendable (Reponse?) -> Void, _ attendue: @escaping @Sendable () -> Bool
    ) -> Void

    private let verrou = NSLock()
    private let g: OpaquePointer
    private let dossier: URL?
    private let identifier: Identifier
    private let demander: Demander?
    private let tailnet: Tailnet
    private var dateReglages: Date?
    private var arret = false
    private var enSession: [String] = []

    /// Sans dossier ni réglages, la garde refuse tout le monde.
    init(
        dossier: URL? = nil,
        reglages: String? = nil,
        identifier: @escaping Identifier = { _ in nil },
        demander: Demander? = nil,
        tailnet: @escaping Tailnet = { nil }
    ) {
        guard let g = tsc_garde_creer() else { fatalError(TsLangue.t("The guard could not start", "La garde n'a pas pu démarrer")) }   // jamais d'hôte sans garde
        self.g = g
        self.dossier = dossier
        self.identifier = identifier
        self.demander = demander
        self.tailnet = tailnet
        tsc_garde_journal(g, { donnees, evenement, appareil, ip, detail in
            guard let donnees, let evenement, let appareil else { return }
            Unmanaged<Garde>.fromOpaque(donnees).takeUnretainedValue().noter(
                String(cString: evenement), String(cString: appareil),
                ip.map { String(cString: $0) }, detail.map { String(cString: $0) }
            )
        }, Unmanaged.passUnretained(self).toOpaque())
        verrou.withLock {
            if let reglages { _ = tsc_garde_regler(g, reglages, reglages.utf8.count) }
            guard let dossier else { return }
            try? FileManager.default.createDirectory(at: dossier, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
            recharger()
            let empreintes = dossier.appendingPathComponent("empreintes.json")
            if FileManager.default.fileExists(atPath: empreintes.path) {
                // Là, mais illisible : personne n'est épinglé à neuf, et il n'est pas remplacé.
                let texte = (try? String(contentsOf: empreintes, encoding: .utf8)) ?? ""
                tsc_garde_lire_empreintes(g, texte, texte.utf8.count)
            }
            noter("demarrage", "ce Mac", nil, nil)
        }
    }

    deinit { tsc_garde_detruire(g) }

    private static func maintenant() -> UInt64 { DispatchTime.now().uptimeNanoseconds / 1_000_000 }

    // MARK: - Fichiers (verrou tenu)

    private func noter(_ evenement: String, _ appareil: String, _ ip: String?, _ detail: String?) {
        if evenement == "session_ouverte" { enSession.append(appareil) }
        if evenement == "session_fermee", let i = enSession.firstIndex(of: appareil) { enSession.remove(at: i) }
        guard let dossier else { return }
        let format = DateFormatter()
        format.locale = Locale(identifier: "en_US_POSIX")
        format.dateFormat = "yyyy-MM-dd'T'HH:mm:ssZ"
        guard let ligne = tsc_ligne_journal(format.string(from: Date()), evenement, appareil, ip, detail) else { return }
        defer { tsc_liberer(ligne) }
        let url = dossier.appendingPathComponent("journal.jsonl")
        let fd = open(url.path, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0o600)
        guard fd >= 0 else { return }
        defer { close(fd) }
        let octets = Array((String(cString: ligne) + "\n").utf8)
        _ = octets.withUnsafeBytes { write(fd, $0.baseAddress, $0.count) }
    }

    /// Relit garde.json s'il a changé ; illisible, les réglages d'avant restent (ou personne n'entre).
    private func recharger() {
        guard let dossier else { return }
        let url = dossier.appendingPathComponent("garde.json")
        func date() -> Date? {
            (try? FileManager.default.attributesOfItem(atPath: url.path))?[.modificationDate] as? Date
        }
        if date() == nil, let defaut = tsc_reglages_defaut() {
            ecrire(String(cString: defaut), dans: url)
        }
        guard let d = date(), d != dateReglages, let texte = try? String(contentsOf: url, encoding: .utf8) else { return }
        dateReglages = d
        if !tsc_garde_regler(g, texte, texte.utf8.count) {
            NSLog("%@", TsLangue.t("TailscaleConnect: garde.json cannot be read, previous settings kept", "TailscaleConnect : garde.json illisible, réglages précédents conservés"))
        }
    }

    private func sauverEmpreintes() {
        guard let json = tsc_garde_empreintes_a_ecrire(g) else { return }
        defer { tsc_liberer(json) }
        if let dossier { ecrire(String(cString: json) + "\n", dans: dossier.appendingPathComponent("empreintes.json")) }
    }

    @discardableResult
    private func ecrire(_ texte: String, dans url: URL) -> Bool {
        do {
            try Data(texte.utf8).write(to: url, options: .atomic)
            try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: url.path)
            return true
        } catch {
            NSLog("%@", TsLangue.t("TailscaleConnect: cannot write \(url.lastPathComponent)", "TailscaleConnect : \(url.lastPathComponent) impossible à écrire"))
            return false
        }
    }

    // MARK: - Requêtes

    /// Nil : laisser passer. Peut attendre l'accord près d'une minute, sans retenir le fil ni le serveur.
    func filtrer(ip: String?, reseauLocal: Bool, methode: String, chemin: String) async -> Refus? {
        let adresse = ip ?? ""
        let qui = reseauLocal || adresse.isEmpty ? nil : await identifier(adresse)
        func examiner() -> tsc_decision_t {      // verrou tenu
            adresse.withCString { ipC in
                (qui?.nom ?? "").withCString { nomC in
                    (qui?.id ?? "").withCString { idC in
                        var appelant = tsc_appelant_t(ip: ipC, nom: nomC, id: idC, reseau_local: reseauLocal)
                        return tsc_garde_examiner(g, Self.maintenant(), &appelant, methode, chemin)
                    }
                }
            }
        }
        let decision: tsc_decision_t? = verrou.withLock {
            guard !arret else { return nil }
            recharger()
            let d = examiner()
            sauverEmpreintes()
            return d
        }
        guard let decision else { return Refus(statut: 503, message: TsLangue.t("The host is stopping.", "L'hôte s'arrête.")) }
        if decision.verdict == TSC_LAISSER { return nil }
        if decision.verdict != TSC_ATTENDRE {
            return Refus(statut: Int(decision.statut), message: decision.message.map { String(cString: $0) } ?? "")
        }
        if decision.demander, let demander {
            var copie = decision.nom
            let nom = withUnsafeBytes(of: &copie) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
            demander(nom, adresse, decision.controle, { [weak self] reponse in
                guard let self else { return }
                self.verrou.withLock {
                    if let reponse {
                        _ = tsc_garde_repondre(self.g, Self.maintenant(), adresse, reponse != .non, "fenêtre")
                    } else {
                        tsc_garde_sans_reponse(self.g, Self.maintenant(), adresse)
                    }
                }
                if reponse == .toujours { Task { _ = await self.changer(nom: nom, action: "toujours") } }
            }, { [weak self] in
                guard let self else { return false }
                return self.verrou.withLock { !self.arret && tsc_garde_etat(self.g, Self.maintenant(), adresse) == TSC_EN_ATTENTE }
            })
        }
        while true {
            let (etat, fini) = verrou.withLock { (tsc_garde_etat(g, Self.maintenant(), adresse), arret) }
            if fini || Task.isCancelled { return Refus(statut: 503, message: TsLangue.t("The host is stopping.", "L'hôte s'arrête.")) }
            if etat == TSC_ACCORDE {
                // L'accord a pu être donné pour regarder seulement : cette requête-ci est jugée avec lui.
                let apres = verrou.withLock { examiner() }
                if apres.verdict == TSC_LAISSER { return nil }
                return Refus(statut: apres.verdict == TSC_REFUSER ? Int(apres.statut) : 403, message: apres.message.map { String(cString: $0) } ?? "")
            }
            if etat == TSC_REFUSE { return Refus(statut: 403, message: TsLangue.t("Refused on the Mac.", "Accès refusé sur le Mac.")) }
            if etat != TSC_EN_ATTENTE {
                return Refus(statut: 403, message: TsLangue.t("No answer on the Mac. Reload the page to ask again.", "Pas de réponse sur le Mac. Rechargez la page pour redemander."))
            }
            try? await Task.sleep(for: .milliseconds(250))
        }
    }

    var reseauLocal: Bool {
        verrou.withLock {
            recharger()
            return tsc_garde_reseau_local(g)
        }
    }

    func regarderSeulement(_ ip: String?) -> Bool {
        guard let ip else { return true }
        return verrou.withLock { tsc_garde_regarder_seulement(g, ip) }
    }

    // MARK: - Sessions, commande

    /// Environ une fois par seconde. Renvoie les noms à afficher si quelque chose a changé.
    func tour(_ ips: [String]) -> [String]? {
        verrou.withLock {
            recharger()
            let avant = enSession
            let copies = ips.map { strdup($0) }
            defer { copies.forEach { free($0) } }
            let pointeurs = copies.map { UnsafePointer($0) }
            pointeurs.withUnsafeBufferPointer { tsc_garde_tour(g, Self.maintenant(), $0.baseAddress, Int32($0.count)) }
            return enSession == avant ? nil : enSession
        }
    }

    /// Sessions à fermer parmi ces adresses : appareil retiré de la liste ou refusé, réseau local refermé. Déjà notées au journal.
    func aFermer(_ ips: [String]) -> [String] {
        verrou.withLock {
            Set(ips).filter { ip in
                guard !tsc_garde_session_permise(g, ip) else { return false }
                tsc_garde_noter_arret(g, ip)
                return true
            }.sorted()
        }
    }

    /// minutes : 0, durée des réglages ; sinon la session s'arrête au bout de ce temps. regarder : sans rien toucher, pour cette fois.
    func decider(nom: String, accepter: Bool, minutes: Int = 0, regarder: Bool = false) -> Int {
        verrou.withLock {
            recharger()
            guard accepter else { return Int(tsc_garde_repondre_nom(g, Self.maintenant(), nom, false, "commande")) }
            var accord = tsc_accord_t(duree_min: Int32(clamping: minutes), regarder: regarder)
            return Int(tsc_garde_accorder_nom(g, Self.maintenant(), nom, &accord, "commande"))
        }
    }

    // MARK: - Liste des appareils, pour la commande et le menu de l'icône

    /// L'identifiant vient de Tailscale, jamais de l'appelant.
    func changer(nom: String, action: String) async -> (fait: Bool, message: String) {
        let noeuds = await tailnet()
        return verrou.withLock {
            guard let dossier, !arret else { return (false, TsLangue.t("The host is starting or stopping.", "L'hôte démarre ou s'arrête.")) }
            recharger()      // crée le fichier s'il manque
            let url = dossier.appendingPathComponent("garde.json"), connues = dossier.appendingPathComponent("empreintes.json")
            let avant = (try? String(contentsOf: url, encoding: .utf8)) ?? ""
            let empreintes: String? = FileManager.default.fileExists(atPath: connues.path) ? ((try? String(contentsOf: connues, encoding: .utf8)) ?? "") : nil
            var res = TSC_CHG_ILLISIBLE
            let apres = Self.avecPaires(noeuds) { p, n in tsc_liste_changer(avant, empreintes, p, n, nom, action, &res) }
            if let apres {
                defer { tsc_liste_liberer(apres) }
                guard ecrire(String(cString: apres), dans: url) else { return (false, TsLangue.t("Cannot write garde.json.", "Impossible d'écrire garde.json.")) }
                var detail: UnsafePointer<CChar>?
                if let evenement = tsc_changement_evenement(action, &detail) {
                    noter(String(cString: evenement), nom, nil, detail.map { String(cString: $0) })
                }
                dateReglages = nil
                recharger()
            }
            var message = [CChar](repeating: 0, count: 256)
            tsc_changement_message(res, nom, action, &message, message.count)
            return (res == TSC_CHG_FAIT, String(cString: message))
        }
    }

    func liste() async -> [String: Any] {
        let noeuds = await tailnet()
        let reglages = verrou.withLock { () -> String? in
            recharger()
            return dossier.flatMap { try? String(contentsOf: $0.appendingPathComponent("garde.json"), encoding: .utf8) }
        }
        return Self.objet(Self.avecPaires(noeuds) { p, n in tsc_liste_json(reglages, p, n) }) ?? ["appareils": []]
    }

    func historique(max: Int) -> [String: Any] {
        guard let url = dossier?.appendingPathComponent("journal.jsonl"), let f = try? FileHandle(forReadingFrom: url) else { return ["evenements": []] }
        defer { try? f.close() }
        let taille = (try? f.seekToEnd()) ?? 0, garde: UInt64 = 512 * 1024      // la fin suffit
        try? f.seek(toOffset: taille > garde ? taille - garde : 0)
        let texte = String(decoding: (try? f.readToEnd()) ?? Data(), as: UTF8.self)
        return Self.objet(tsc_historique_json(texte, max)) ?? ["evenements": []]
    }

    private static func avecPaires<R>(_ noeuds: [Noeud]?, _ f: (UnsafePointer<tsc_pair_t>?, Int) -> R) -> R {
        guard let noeuds else { return f(nil, 0) }
        var paires = [tsc_pair_t](repeating: tsc_pair_t(), count: max(noeuds.count, 1))
        for (i, n) in noeuds.enumerated() { tsc_pair_remplir(&paires[i], n.dns, n.id, n.os, n.ip, n.enLigne) }
        return paires.withUnsafeBufferPointer { f($0.baseAddress, noeuds.count) }
    }

    private static func objet(_ json: UnsafeMutablePointer<CChar>?) -> [String: Any]? {
        guard let json else { return nil }
        defer { tsc_liste_liberer(json) }
        return (try? JSONSerialization.jsonObject(with: Data(String(cString: json).utf8))) as? [String: Any]
    }

    func couper(sessionsFermees: Int) {
        verrou.withLock { tsc_garde_couper(g, Self.maintenant(), Int32(sessionsFermees)) }
    }

    func etat() -> [String: Any] {
        let texte: String = verrou.withLock {
            recharger()
            guard let json = tsc_garde_etat_json(g, Self.maintenant()) else { return "{}" }
            defer { tsc_liberer(json) }
            return String(cString: json)
        }
        return (try? JSONSerialization.jsonObject(with: Data(texte.utf8))) as? [String: Any] ?? [:]
    }

    /// Rend la main à toutes les requêtes qui attendent.
    func arreter() {
        verrou.withLock {
            guard !arret else { return }
            arret = true
            if dossier != nil { noter("arret", "ce Mac", nil, nil) }
        }
    }
}

/// Identité des appareils du tailnet, par le programme Tailscale vérifié de l'hôte (`tailscale status`), gardée 20 s.
actor IdentitesTailnet {
    private var parAdresse: [String: Garde.Identite] = [:]
    private var lues = ContinuousClock.now
    private var pretes = false

    func identite(_ ip: String) async -> Garde.Identite? {
        if pretes, lues.duration(to: .now) < .seconds(20), let connue = parAdresse[ip] { return connue }
        let noeuds: [TSAccess.Node]? = await withCheckedContinuation { cont in
            TSAccess.peers { cont.resume(returning: try? $0.get()) }
        }
        guard let noeuds else { return nil }        // Tailscale ne répond pas : inconnu, donc refusé
        var suivantes: [String: Garde.Identite] = [:]
        for noeud in noeuds {
            for adresse in noeud.TailscaleIPs ?? [] { suivantes[adresse] = Garde.Identite(nom: noeud.DNSName, id: noeud.ID) }
        }
        parAdresse = suivantes
        lues = .now
        pretes = true
        return suivantes[ip]
    }
}

extension Garde {
    /// Les appareils du tailnet, par le même programme Tailscale vérifié que les identités.
    static let duTailnet: Tailnet = {
        let noeuds: [TSAccess.Node]? = await withCheckedContinuation { cont in
            TSAccess.peers { cont.resume(returning: try? $0.get()) }
        }
        return noeuds?.map { Noeud(dns: $0.DNSName, id: $0.ID, os: $0.OS, ip: $0.TailscaleIPs?.first ?? "", enLigne: $0.Online) }
    }
}
