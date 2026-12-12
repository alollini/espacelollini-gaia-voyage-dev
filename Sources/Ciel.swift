// GaiaVoyage — chargement des données : ciel.bin (couleurs, étoiles, galaxies) et destinations.txt
import Foundation
import Metal
import simd

let PC_PAR_AL = 1.0 / 3.26156

final class Ciel {
    let lut: MTLBuffer, fdl: MTLBuffer, etoiles: MTLBuffer, galaxies: MTLBuffer
    let feuillesGPU: MTLBuffer, rayons: MTLBuffer
    let tablesGPU: MTLBuffer          // 0.11 : tables de comptage, lues par le GPU (magnitude d'après le rang)
    let nEtoiles: Int, nGalaxies: Int, nFeuilles: Int
    // Feuilles, côté processeur : pour choisir à chaque image celles qu'on lit, et combien d'étoiles dans chacune
    let centres: [SIMD3<Double>], rayonsFeuilles: [Double], nombres: [UInt32], diffuses: [Bool]
    let tables: [UInt16]              // 32 par feuille : nombre d'étoiles de magnitude absolue < -10, -9, …, +21
    // Lueur des étoiles qu'on ne lit pas (budget) : pour chaque seuil, lumière totale des étoiles NON comptées
    // (10^(-0,4 M), vue à 10 pc) et leur couleur moyenne ; centre des étoiles de la feuille et dispersion (pc)
    let lumieres: [Float], couleursLueur: [UInt8]
    let centresEtoiles: [SIMD3<Double>], dispersions: [Double]
    let densiteLocale: Float          // étoiles/pc³ autour du Soleil (pour le complément)
    let partNainesBlanches: Float
    // Règle de sélection du catalogue (pour que le complément n'ajoute pas d'étoiles déjà présentes) :
    // magnitude séparant brillantes et faibles, erreur de parallaxe relative admise pour chacune
    let catalogueLimite: Float, precisionBrillantes: Float, precisionFaibles: Float
    static let maxComplement = 600_000

    // Format de ciel.bin (version 4, 0.11 ; version 3 de 0.6 à 0.10) : en-tête de 128 octets (« GVOY », version,
    // nombres, positions des blocs, densité locale, règle de sélection), 256 couleurs, fonction de luminosité
    // (64 × 4 flottants), table des rayons (512 × 64 octets), feuilles (32 octets : centre, demi-côté, début, nombre,
    // drapeaux), tables de comptage (32 entiers de 16 bits par feuille), lumières (32 flottants par feuille), couleurs
    // (32 octets), centres et dispersions (4 flottants), étoiles (6 octets ; 8 en version 3), galaxies (48 octets).
    // Voir Outils/preparer_donnees.py (« ciel.bin version 4 ») ; Outils/convertir_ciel_v4.py convertit un fichier v3.
    init?(url: URL, device: MTLDevice) {
        guard let d = try? Data(contentsOf: url, options: .alwaysMapped), d.count >= 128,
              d.prefix(4) == Data("GVOY".utf8) else { return nil }
        func entier(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func reel(_ o: Int) -> Float { d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Float.self) } }
        guard entier(4) == 4 else { return nil }          // 0.11 : étoiles sur 6 octets (version 3 : 8)
        let ne = entier(8), ng = entier(12), oL = entier(16), oE = entier(20), oG = entier(24), oF = entier(28)
        let nf = entier(52), oFe = entier(56), oT = entier(60), oR = entier(64)
        let oLu = entier(68), oCo = entier(72), oCe = entier(76)
        guard ne > 0, nf > 0, oL + 4096 <= d.count, oF + 1024 <= d.count, oR + 32768 <= d.count,
              oFe + nf * 32 <= d.count, oT + nf * 64 <= d.count, oLu + nf * 128 <= d.count, oCo + nf * 32 <= d.count,
              oCe + nf * 16 <= d.count, oE + ne * 6 <= d.count, oG + ng * 48 <= d.count
        else { return nil }
        func tampon(_ o: Int, _ n: Int) -> MTLBuffer? {
            if n == 0 { return device.makeBuffer(length: 64, options: .storageModeShared) }
            return d.withUnsafeBytes { device.makeBuffer(bytes: $0.baseAddress! + o, length: n, options: .storageModeShared) }
        }
        guard let l = tampon(oL, 4096), let f = tampon(oF, 1024), let g = tampon(oG, ng * 48),
              let e = tampon(oE, ne * 6), let fe = tampon(oFe, nf * 32), let r = tampon(oR, 32768),
              let tg = tampon(oT, nf * 64) else { return nil }
        lut = l; fdl = f; etoiles = e; galaxies = g; feuillesGPU = fe; rayons = r; tablesGPU = tg
        nEtoiles = ne; nGalaxies = ng; nFeuilles = nf
        var c = [SIMD3<Double>](), rf = [Double](), nb = [UInt32](), di = [Bool](), t = [UInt16]()
        var lu = [Float](), co = [UInt8](), ce = [SIMD3<Double>](), ds = [Double]()
        c.reserveCapacity(nf); rf.reserveCapacity(nf); nb.reserveCapacity(nf); di.reserveCapacity(nf)
        t.reserveCapacity(nf * 32); lu.reserveCapacity(nf * 32); co.reserveCapacity(nf * 32)
        ce.reserveCapacity(nf); ds.reserveCapacity(nf)
        d.withUnsafeBytes { b in
            for i in 0..<nf {
                let o = oFe + i * 32
                func lf(_ k: Int) -> Double { Double(b.loadUnaligned(fromByteOffset: o + 4 * k, as: Float.self)) }
                c.append(SIMD3(lf(0), lf(1), lf(2)))
                rf.append(lf(3) * 1.7320508)                     // demi-côté -> rayon de la sphère englobante
                nb.append(b.loadUnaligned(fromByteOffset: o + 20, as: UInt32.self))
                di.append(b.loadUnaligned(fromByteOffset: o + 24, as: UInt32.self) & 1 != 0)
                func lc(_ k: Int) -> Double {
                    Double(b.loadUnaligned(fromByteOffset: oCe + 16 * i + 4 * k, as: Float.self))
                }
                ce.append(SIMD3(lc(0), lc(1), lc(2))); ds.append(lc(3))
            }
            for k in 0..<(nf * 32) {
                t.append(b.loadUnaligned(fromByteOffset: oT + 2 * k, as: UInt16.self))
                lu.append(b.loadUnaligned(fromByteOffset: oLu + 4 * k, as: Float.self))
                co.append(b.load(fromByteOffset: oCo + k, as: UInt8.self))
            }
        }
        centres = c; rayonsFeuilles = rf; nombres = nb; diffuses = di; tables = t
        lumieres = lu; couleursLueur = co; centresEtoiles = ce; dispersions = ds
        densiteLocale = reel(32); partNainesBlanches = reel(36)
        catalogueLimite = reel(40); precisionBrillantes = reel(44); precisionFaibles = reel(48)
    }
}

// Rayon du Soleil (pc) ; rayon de Schwarzschild « agrandi » d'un trou noir : un vrai trou de 10 masses solaires
// mesure 30 km, invisible à l'échelle du voyage ; on le montre comme s'il faisait 1e-5 AL par masse solaire
// (6 unités astronomiques pour 10 masses solaires), les proportions entre trous restant justes.
let RSOL_PC = 2.2546e-8
func rayonTrouNoir(_ masse: Double) -> Double { 1e-5 * max(masse, 1) * PC_PAR_AL }

// Taille à l'écran selon la masse (part de la largeur de l'écran, au moment de la contemplation)
//   étoile (0.9) : 1 masse solaire -> 18 % (10 % en 0.8 : Soleil trop petit) ; 20 masses solaires -> 33 %
//   (diamètre du disque) ; entre les deux, en puissance 0,2
//   trou noir : 6 masses solaires -> ombre de 2 % (petit au milieu de l'écran) ; 25 -> 10 % ; 37 -> 15 %
// 0.9 : la part est maintenant exacte (perspective : tangentes, et non angles proportionnels ; avant, 9 % de moins)
func fractionEtoile(_ masse: Double) -> Double { min(max(0.18 * pow(max(masse, 0.05), 0.2), 0.08), 0.40) }
func fractionOmbre(_ masse: Double) -> Double { min(max(0.02 * pow(max(masse, 1) / 6, 1.1), 0.012), 0.16) }
// style d'un trou noir : réglage forcé (1 actif, 2 calme, 3 dormant) ou, à 0, selon la masse :
// moins de 7,5 masses solaires : dormant (le vrai visage, lisse) ; jusqu'à 25 : calme ; au-delà : actif
func styleTrouNoir(_ masse: Double, _ reglage: Double) -> Int {
    let r = Int(reglage.rounded())
    if r >= 1 && r <= 3 { return r }
    return masse < 7.5 ? 3 : (masse < 25 ? 2 : 1)
}

struct Destination {
    let nom: String
    let type: String
    let centre: SIMD3<Double>     // pc, repère galactique héliocentrique
    let distanceAL: Double        // depuis le Soleil
    let vue: Double               // distance d'observation (pc)
    var rayon = 0.0               // étoile : rayon (rayons du Soleil ; 0 = inconnu)
    var bv = 0.65                 // étoile, ou compagnon d'un trou noir : indice de couleur B-V
    var mv = 99.0                 // étoile : magnitude absolue V (99 = inconnue)
    var masse = 0.0               // étoile ou trou noir : masse (masses solaires ; 0 = inconnue)
    var compagnon = ""            // trou noir : nature du compagnon
    var periode = 0.0             // trou noir : période de l'orbite du compagnon (jours)

    var libelle: String {
        switch type {
        case "etoile": return "étoile"
        case "trou_noir": return "trou noir dormant"
        case "amas_ouvert": return "amas ouvert"
        case "amas_globulaire": return "amas globulaire"
        case "nebuleuse_emission": return "nébuleuse en émission"
        case "nebuleuse_planetaire": return "nébuleuse planétaire"
        case "nebuleuse_sombre": return "nuage sombre"
        case "reste_supernova": return "reste de supernova"
        case "extremite": return "limite du catalogue"
        default: return type.replacingOccurrences(of: "_", with: " ")
        }
    }
}

// Rotation équatorial (ICRS) -> galactique : la même que dans Outils/preparer_donnees.py
private let A_G = simd_double3x3(rows: [
    SIMD3(-0.0548755604162154, -0.8734370902348850, -0.4838350155487132),
    SIMD3( 0.4941094278755837, -0.4448296299600112,  0.7469822444972189),
    SIMD3(-0.8676661490190047, -0.1980763734312015,  0.4559837761750669)])

private func sexagesimal(_ s: String) -> Double? {      // "05:35:17.3" ou "-05:23:28" -> nombre décimal
    let t = s.trimmingCharacters(in: .whitespaces)
    let neg = t.hasPrefix("-")
    let p = t.split(separator: ":").compactMap { Double($0.trimmingCharacters(in: CharacterSet(charactersIn: "+- "))) }
    guard !p.isEmpty else { return nil }
    let v = p[0] + (p.count > 1 ? p[1] / 60 : 0) + (p.count > 2 ? p[2] / 3600 : 0)
    return neg ? -v : v
}

func lireDestinations(_ url: URL?, champ: Double = 60) -> [Destination] {
    let champRad = min(max(champ, 10), 150) * Double.pi / 180
    // demi-angle sous lequel un objet occupe la part f de la largeur de l'écran (champ horizontal)
    func demiAngle(_ f: Double) -> Double { atan(f * tan(0.5 * champRad)) }
    guard let url = url, let s = try? String(contentsOf: url, encoding: .utf8) else { return [] }
    var out: [Destination] = []
    for ligne in s.components(separatedBy: .newlines) where !ligne.hasPrefix("#") {
        let c = ligne.split(separator: ";").map { $0.trimmingCharacters(in: .whitespaces) }
        func nombre(_ i: Int) -> Double? { i < c.count ? Double(c[i].replacingOccurrences(of: ",", with: ".")) : nil }
        guard c.count >= 6, let ad = sexagesimal(c[2]), let de = sexagesimal(c[3]), let dist = nombre(4) else { continue }
        let type = c[1]
        var rayon = 0.0, bv = 0.65, mv = 99.0, masse = 0.0, comp = "", per = 0.0
        if type == "etoile" { rayon = nombre(6) ?? 0; bv = nombre(7) ?? 0.65; mv = nombre(8) ?? 99; masse = nombre(9) ?? 0 }
        if type == "trou_noir" { masse = nombre(6) ?? 10; comp = c.count > 7 ? c[7] : ""; bv = nombre(8) ?? 0.7; per = nombre(9) ?? 0 }
        // distance de vue : donnée (AL), ou « auto » : selon la masse (voir fractionEtoile et fractionOmbre), ou
        // 9 rayons pour une étoile dont la masse n'est pas donnée
        let vue: Double
        if let v = nombre(5) { vue = max(v, 1e-12) * PC_PAR_AL }
        else if type == "etoile" && rayon > 0 && masse > 0 {
            vue = rayon * RSOL_PC / sin(demiAngle(fractionEtoile(masse)))
        } else if type == "etoile" && rayon > 0 { vue = 9 * rayon * RSOL_PC }
        else if type == "trou_noir" {
            vue = 2.598 / sin(demiAngle(fractionOmbre(masse))) * rayonTrouNoir(masse)
        } else { vue = PC_PAR_AL }
        let a = ad * 15 * .pi / 180, d = de * .pi / 180
        let u = SIMD3(cos(d) * cos(a), cos(d) * sin(a), sin(d))
        out.append(Destination(nom: c[0], type: type, centre: A_G * u * (dist * PC_PAR_AL), distanceAL: dist, vue: vue,
                               rayon: rayon, bv: bv, mv: mv, masse: masse, compagnon: comp, periode: per))
    }
    return out
}
