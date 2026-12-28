// GaiaVoyage r23 — jeux de données « NOM.dataset » (conteneur GVDS, version 1 : disposition en tête de
// Outils/faire_dataset.py). Les données ne sont plus des fichiers séparés dans le paquet : l'application lit le jeu
// posé à côté d'elle (ou dans ses ressources : MINIMAL y est mis par build.sh) et ses règles (entrée « regles » :
// cadence, halos, complément). Même lecture que PC/jeu.c.
import Foundation
import simd

final class Jeu {
    static let noms = ["TEST", "MINIMAL", "MEDIUM", "ENORME"]      // toujours dans cet ordre
    static let revisionMin = 2                                     // r23 : règles dans le jeu, table de luminosité étendue
    enum Etat { case bon, absent, abime, ancien, sansCatalogue }
    struct Vu { let etat: Etat; let jeu: Jeu?; let mo: Double }

    let nom: String
    let revision: Int
    let mo: Double                     // taille du fichier (Mo)
    private let carte: Data            // le fichier entier, lu à la demande par le système (mémoire paginée)
    private let entrees: [String: (format: String, pos: Int, taille: Int, crc: UInt32)]
    // règles (voir Outils/fabriquer_datasets.py) ; par défaut : celles de MEDIUM
    private(set) var cadenceMax = 30.0                              // images par seconde au plus ; r40 : lu, plus suivi (Niveau.cadenceClasse)
    private(set) var haloBV = 0.85, haloAbsolue = -99.0, haloMag = 3.0
    private(set) var complement = 1.0
    private(set) var compMag = 99.0, compSoleil = 0.0, compAbsolue = -99.0, compBulle = 0.0
    private(set) var bulles: [SIMD3<Double>] = []

    private static let tableCRC: [UInt32] = (0..<256).map { i -> UInt32 in
        var v = UInt32(i)
        for _ in 0..<8 { v = (v & 1) != 0 ? 0xEDB8_8320 ^ (v >> 1) : v >> 1 }
        return v
    }
    private static func crc(_ d: Data, zeroA: Int = -1) -> UInt32 {     // zeroA : 4 octets lus comme 0 (le CRC lui-même)
        var c: UInt32 = 0xFFFF_FFFF
        d.withUnsafeBytes { (b: UnsafeRawBufferPointer) in
            tableCRC.withUnsafeBufferPointer { t in
                for i in 0..<b.count {
                    let x: UInt8 = (zeroA >= 0 && i >= zeroA && i < zeroA + 4) ? 0 : b[i]
                    c = t[Int((c ^ UInt32(x)) & 0xFF)] ^ (c >> 8)
                }
            }
        }
        return ~c
    }

    // Ouvre un fichier : (jeu, .bon), ou (nil, la raison du refus)
    static func ouvrir(_ url: URL) -> (Jeu?, Etat) {
        guard FileManager.default.fileExists(atPath: url.path) else { return (nil, .absent) }
        guard let d = try? Data(contentsOf: url, options: .alwaysMapped), d.count >= 128 else { return (nil, .abime) }
        func u32(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func u64(_ o: Int) -> Int { Int(clamping: d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt64.self) }) }
        func texte(_ o: Int, _ n: Int) -> String {
            String(decoding: d.subdata(in: o..<(o + n)).prefix { $0 != 0 }, as: UTF8.self)
        }
        guard d.subdata(in: 0..<4) == Data("GVDS".utf8), u32(4) == 1 else { return (nil, .abime) }
        let n = u32(8)
        guard n > 0, n <= 64, d.count >= 64 + 64 * n, u64(48) == d.count,
              crc(d.subdata(in: 0..<(64 + 64 * n)), zeroA: 56) == UInt32(u32(56)) else { return (nil, .abime) }
        var e: [String: (format: String, pos: Int, taille: Int, crc: UInt32)] = [:]
        for i in 0..<n {
            let t = 64 + 64 * i
            let pos = u64(t + 40), taille = u64(t + 48)
            guard pos <= d.count, taille <= d.count - pos else { return (nil, .abime) }
            e[texte(t, 24)] = (texte(t + 24, 12), pos, taille, UInt32(u32(t + 56)))
        }
        let j = Jeu(nom: texte(16, 32), revision: u32(12), carte: d, entrees: e)
        if j.revision < revisionMin { return (nil, .ancien) }
        guard let c = e["ciel"], c.format == "ciel-5" else { return (nil, .sansCatalogue) }
        guard let r = j.donnees("regles", format: "texte") else { return (nil, .abime) }
        j.lireRegles(String(decoding: r, as: UTF8.self))
        return (j, .bon)
    }

    private init(nom: String, revision: Int, carte: Data,
                 entrees: [String: (format: String, pos: Int, taille: Int, crc: UInt32)]) {
        self.nom = nom; self.revision = revision; self.carte = carte; self.entrees = entrees
        mo = Double(carte.count) / 1e6
    }

    // Une entrée, copiée (indices à partir de 0, comme un fichier lu seul) ; nil : absente, autre format, ou abîmée
    func donnees(_ nom: String, format: String) -> Data? {
        guard let e = entrees[nom], e.format == format, e.taille > 0 else { return nil }
        let d = carte.subdata(in: e.pos..<(e.pos + e.taille))
        return Jeu.crc(d) == e.crc ? d : nil
    }

    private func lireRegles(_ t: String) {
        for brute in t.split(separator: "\n") {
            let ligne = brute.split(separator: "#", maxSplits: 1, omittingEmptySubsequences: false).first ?? ""
            let kv = ligne.split(separator: "=", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            guard kv.count == 2 else { continue }
            let v = kv[1].split(separator: " ").compactMap { Double($0) }
            guard let a = v.first else { continue }
            switch kv[0] {
            case "bulle": if v.count == 3 { bulles.append(SIMD3<Double>(v[0], v[1], v[2])) }
            case "cadence_max": cadenceMax = a
            case "halo_bv": haloBV = a
            case "halo_absolue": haloAbsolue = a
            case "halo_mag": haloMag = a
            case "complement": complement = a
            case "complement_mag": compMag = a
            case "complement_soleil_pc": compSoleil = a
            case "complement_absolue": compAbsolue = a
            case "complement_bulle_pc": compBulle = a
            default: break
            }
        }
    }

    // Les quatre jeux possibles : dans le dossier de l'app (à côté d'elle), sinon dans les ressources du paquet
    static func chercher(_ res: Ressources) -> [Vu] {
        noms.map { nom in
            guard let u = res.url(nom + ".dataset") else { return Vu(etat: .absent, jeu: nil, mo: 0) }
            let (j, e) = ouvrir(u)
            return Vu(etat: e, jeu: j, mo: j?.mo ?? 0)
        }
    }

    // Choix sans question (économiseur, ou un seul jeu) : le jeu voulu pour ce niveau de qualité (0 à 9), sinon le
    // plus proche plus petit, sinon le plus proche plus grand
    static func automatique(_ vus: [Vu], niveau: Int) -> Int? {
        let voulu = niveau >= 9 ? 3 : (niveau >= 6 ? 2 : (niveau >= 3 ? 1 : 0))     // r24 : nouvelle échelle (Materiel.swift)
        for i in stride(from: voulu, through: 0, by: -1) where vus[i].jeu != nil { return i }
        for i in (voulu + 1)..<max(voulu + 1, vus.count) where vus[i].jeu != nil { return i }
        return nil
    }

    static func raison(_ e: Etat) -> String {
        switch e {
        case .ancien: return Langue.t("trop ancien pour cette version : télécharger la révision actuelle")
        case .sansCatalogue: return Langue.t("ce jeu ne contient pas de catalogue pour GaiaVoyage")
        default: return Langue.t("fichier abîmé ou incomplet : le télécharger de nouveau")
        }
    }

    // Explication des fichiers refusés (une ligne chacun), puis, s'il n'y a aucun jeu lisible, la marche à suivre
    static func explication(_ vus: [Vu]) -> String {
        var l: [String] = []
        for (i, v) in vus.enumerated() where v.etat != .bon && v.etat != .absent {
            l.append(noms[i] + ".dataset : " + raison(v.etat))
        }
        if !vus.contains(where: { $0.jeu != nil }) {
            if l.isEmpty { l.append(Langue.t("Aucun jeu de données à côté de GaiaVoyage.")) }
            l.append(Langue.t("Télécharger MINIMAL.dataset ou MEDIUM.dataset :"))
            l.append("github.com/alollini/espacelollini-gaia-voyage-dev  (Releases)")
            l.append(Langue.t("puis le poser dans le dossier de GaiaVoyage et relancer."))
        }
        return l.joined(separator: "\n")
    }

    // Le jeu à ouvrir : celui demandé (choisi dans la fenêtre de l'app) s'il est lisible, sinon le choix automatique
    static func pour(_ res: Ressources, voulu: Int?, niveau: Int) -> Jeu? {
        let vus = chercher(res)
        if let v = voulu, v >= 0, v < vus.count, let j = vus[v].jeu { return j }
        return automatique(vus, niveau: niveau).flatMap { vus[$0].jeu }
    }

    // Les 4 bulles les plus proches de p (pour le shader du complément) : centre, 1 ; (0, 0, 0, 0) s'il en manque
    func bullesProches(_ p: SIMD3<Double>) -> [SIMD4<Float>] {
        var r = [SIMD4<Float>](repeating: SIMD4<Float>(0, 0, 0, 0), count: 4)
        guard compBulle > 0, !bulles.isEmpty else { return r }
        let tri = bulles.map { (simd_length_squared($0 - p), $0) }.sorted { $0.0 < $1.0 }
        for (i, b) in tri.prefix(4).enumerated() { r[i] = SIMD4<Float>(Float(b.1.x), Float(b.1.y), Float(b.1.z), 1) }
        return r
    }
}
