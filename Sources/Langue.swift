// GaiaVoyage 0.10 — textes à l'écran en cinq langues, dans l'ordre du site espacelollini.com : anglais (par défaut),
// français, espagnol, allemand, italien. Touche L de l'app d'essai : la suivante ; réglage « langue » (en, fr, es,
// de, it, ou auto : celle du Mac si elle est dans la liste, sinon l'anglais).
// Les traductions sont dans langues.txt : une ligne par texte, « anglais | français | espagnol | allemand | italien » ;
// la colonne française sert de clé (c'est le texte écrit dans le programme et dans destinations.txt).
import Foundation

enum Langue {
    static let codes = ["en", "fr", "es", "de", "it"]
    static let noms = ["English", "Français", "Español", "Deutsch", "Italiano"]
    private static let regions = ["en_US", "fr_FR", "es_ES", "de_DE", "it_IT"]
    private(set) static var courante = 0                   // indice dans codes
    private static var table: [String: [String]] = [:]     // texte français -> les cinq langues

    static var code: String { codes[courante] }
    static var nom: String { noms[courante] }
    static var locale: Locale { Locale(identifier: regions[courante]) }

    static func charger(_ url: URL?) {
        guard let url = url, let s = try? String(contentsOf: url, encoding: .utf8) else { return }
        var t: [String: [String]] = [:]
        for ligne in s.components(separatedBy: .newlines) where !ligne.hasPrefix("#") {
            let c = ligne.components(separatedBy: "|").map { $0.trimmingCharacters(in: .whitespaces) }
            if c.count == 5 && !c[1].isEmpty { t[c[1]] = c }
        }
        table = t
    }

    static func choisir(_ code: String) {
        var c = code.lowercased()
        if c == "auto" { c = String((Locale.preferredLanguages.first ?? "en").prefix(2)) }
        courante = codes.firstIndex(of: c) ?? 0
    }

    static func suivante() { courante = (courante + 1) % codes.count }

    // Texte dans la langue courante ; %1, %2… remplacés par les valeurs. Sans traduction : le texte français.
    static func t(_ fr: String, _ valeurs: String...) -> String {
        var s = fr
        if let l = table[fr], !l[courante].isEmpty { s = l[courante] }
        for (i, v) in valeurs.enumerated() { s = s.replacingOccurrences(of: "%\(i + 1)", with: v) }
        return s
    }
}
