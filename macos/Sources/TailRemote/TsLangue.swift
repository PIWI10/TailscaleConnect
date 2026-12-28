import CTsGarde
import Foundation

/// TailscaleConnect : nos textes, en anglais ou en français selon macOS. La règle est celle de Linux et de Windows
/// (`shared/tsconnect/tsc_langue.h`) : français si le système l'est, anglais sinon.
enum TsLangue {
    /// À appeler au démarrage, avant tout texte. TSCONNECT_LANGUE (essais) passe devant la langue de macOS.
    static func choisir(_ code: String) {
        let force = ProcessInfo.processInfo.environment["TSCONNECT_LANGUE"] ?? ""
        tsc_langue_choisir(force.isEmpty ? code : force)
    }

    static var code: String { String(cString: tsc_langue_code()) }

    static func t(_ en: String, _ fr: String) -> String { tsc_langue_fr() ? fr : en }

    /// « 2026-12-24T21:04:00+0100 » : « Dec 24 21:04 » ou « 24/12 21:04 » ; nil si ce n'est pas une date.
    static func date(_ quand: String) -> String? {
        var tampon = [CChar](repeating: 0, count: 32)
        let texte = tampon.withUnsafeMutableBufferPointer { t in lire(quand) { tsc_date_montree($0, t.baseAddress, t.count) } }
        return texte.isEmpty ? nil : texte
    }

    /// Commandes et options ont un nom anglais et un nom français, acceptés tous les deux : « accept » ou « accepter ».
    static func arguments(_ args: [String]) -> [String] {
        args.enumerated().map { i, mot in
            i == 1 ? lire(mot, tsc_commande) : i > 2 ? lire(mot, tsc_option) : mot
        }
    }

    /// Le nom d'une commande et l'état d'une demande, comme ils se montrent ; inconnus, ils reviennent tels quels.
    static func commande(_ fr: String) -> String { lire(fr, tsc_commande_montree) }
    static func etat(_ etat: String) -> String { lire(etat, tsc_etat_montre) }

    /// Ces fonctions C rendent le pointeur reçu quand le mot n'a pas de traduction : leur réponse se lit ici, avant que Swift ne libère
    /// le texte. Jamais `String(cString: tsc_…(mot))`.
    private static func lire(_ mot: String, _ f: (UnsafePointer<CChar>) -> UnsafePointer<CChar>?) -> String {
        mot.withCString { p in f(p).map { String(cString: $0) } ?? mot }
    }
}
