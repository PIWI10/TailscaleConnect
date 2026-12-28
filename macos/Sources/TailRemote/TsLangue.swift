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
        let texte = String(cString: tsc_date_montree(quand, &tampon, tampon.count))
        return texte.isEmpty ? nil : texte
    }

    /// Commandes et options ont un nom anglais et un nom français, acceptés tous les deux : « accept » ou « accepter ».
    static func arguments(_ args: [String]) -> [String] {
        args.enumerated().map { i, mot in
            i == 1 ? String(cString: tsc_commande(mot)) : i > 2 ? String(cString: tsc_option(mot)) : mot
        }
    }
}
