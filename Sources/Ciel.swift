// GaiaVoyage — chargement des données : catalogue (ciel.bin : couleurs, étoiles, galaxies ; r23 : entrée « ciel » du
// jeu de données) et destinations.txt
import Foundation
import Metal
import simd

let PC_PAR_AL = 1.0 / 3.26156

final class Ciel {
    let lut: MTLBuffer, fdl: MTLBuffer, etoiles: MTLBuffer, galaxies: MTLBuffer
    let feuillesGPU: MTLBuffer, rayons: MTLBuffer
    let tablesGPU: MTLBuffer          // 0.11 : tables de comptage, lues par le GPU (magnitude d'après le rang)
    // 0.12 : feuilles telles que le GPU les lit (centre et demi-côté en flottants 32 bits, première étoile), pour
    // retrouver une étoile du catalogue (voir jumeau)
    let debuts: [UInt32], centresF: [SIMD3<Float>], demiCotes: [Float]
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

    // Format de ciel.bin (version 5, 0.12 ; version 4 en 0.11, version 3 de 0.6 à 0.10) : en-tête de 128 octets
    // (« GVOY », version, nombres, positions des blocs, densité locale, règle de sélection), 256 couleurs, fonction de
    // luminosité (64 × 4 flottants), table des rayons (512 × 64 octets), feuilles (32 octets : centre, demi-côté,
    // début, nombre, drapeaux), tables de comptage (32 entiers de 16 bits par feuille), lumières (32 flottants par
    // feuille), couleurs (32 octets), centres et dispersions (4 flottants), étoiles (8 octets : positions sur 3 × 17
    // bits, magnitude d'après le rang + 16es, couleur), galaxies (48 octets). Voir Outils/preparer_donnees.py.
    // r23 : d = l'entrée « ciel » du jeu de données (Jeu.donnees), et non plus le fichier ciel.bin
    init?(donnees d: Data, device: MTLDevice) {
        guard d.count >= 128, d.prefix(4) == Data("GVOY".utf8) else { return nil }
        func entier(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func reel(_ o: Int) -> Float { d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Float.self) } }
        guard entier(4) == 5 else { return nil }          // 0.12 : 8 octets, positions sur 17 bits (0.11 : 6, 12 bits)
        let ne = entier(8), ng = entier(12), oL = entier(16), oE = entier(20), oG = entier(24), oF = entier(28)
        let nf = entier(52), oFe = entier(56), oT = entier(60), oR = entier(64)
        let oLu = entier(68), oCo = entier(72), oCe = entier(76)
        guard ne > 0, nf > 0, oL + 4096 <= d.count, oF + 1024 <= d.count, oR + 32768 <= d.count,
              oFe + nf * 32 <= d.count, oT + nf * 64 <= d.count, oLu + nf * 128 <= d.count, oCo + nf * 32 <= d.count,
              oCe + nf * 16 <= d.count, oE + ne * 8 <= d.count, oG + ng * 48 <= d.count
        else { return nil }
        func tampon(_ o: Int, _ n: Int) -> MTLBuffer? {
            if n == 0 { return device.makeBuffer(length: 64, options: .storageModeShared) }
            return d.withUnsafeBytes { device.makeBuffer(bytes: $0.baseAddress! + o, length: n, options: .storageModeShared) }
        }
        guard let l = tampon(oL, 4096), let f = tampon(oF, 1024), let g = tampon(oG, ng * 48),
              let e = tampon(oE, ne * 8), let fe = tampon(oFe, nf * 32), let r = tampon(oR, 32768),
              let tg = tampon(oT, nf * 64) else { return nil }
        lut = l; fdl = f; etoiles = e; galaxies = g; feuillesGPU = fe; rayons = r; tablesGPU = tg
        nEtoiles = ne; nGalaxies = ng; nFeuilles = nf
        var c = [SIMD3<Double>](), rf = [Double](), nb = [UInt32](), di = [Bool](), t = [UInt16]()
        var lu = [Float](), co = [UInt8](), ce = [SIMD3<Double>](), ds = [Double]()
        var db = [UInt32](), cf = [SIMD3<Float>](), hf = [Float]()
        c.reserveCapacity(nf); rf.reserveCapacity(nf); nb.reserveCapacity(nf); di.reserveCapacity(nf)
        t.reserveCapacity(nf * 32); lu.reserveCapacity(nf * 32); co.reserveCapacity(nf * 32)
        ce.reserveCapacity(nf); ds.reserveCapacity(nf)
        d.withUnsafeBytes { b in
            for i in 0..<nf {
                let o = oFe + i * 32
                func lf(_ k: Int) -> Double { Double(b.loadUnaligned(fromByteOffset: o + 4 * k, as: Float.self)) }
                c.append(SIMD3(lf(0), lf(1), lf(2)))
                func lfl(_ k: Int) -> Float { b.loadUnaligned(fromByteOffset: o + 4 * k, as: Float.self) }
                cf.append(SIMD3<Float>(lfl(0), lfl(1), lfl(2))); hf.append(lfl(3))
                db.append(b.loadUnaligned(fromByteOffset: o + 16, as: UInt32.self))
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
        debuts = db; centresF = cf; demiCotes = hf
        lumieres = lu; couleursLueur = co; centresEtoiles = ce; dispersions = ds
        densiteLocale = reel(32); partNainesBlanches = reel(36)
        catalogueLimite = reel(40); precisionBrillantes = reel(44); precisionFaibles = reel(48)
    }

    // 0.12 : l'étoile du catalogue la plus proche de p (à moins de `rayon` pc), de magnitude absolue M à `tol` près :
    // sa position telle que le GPU la décode (flottants 32 bits), son mot (magnitude, couleur, rayon) et sa magnitude.
    // Sert à poser chaque étoile de destinations.txt exactement sur son point du catalogue : les coordonnées du
    // fichier, arrondies (distance au dixième d'année-lumière), la plaçaient jusqu'à 0,015 pc à côté ; en approchant,
    // la tache du catalogue partait sur le côté, puis l'étoile détaillée apparaissait au milieu de l'écran.
    func jumeau(de p: SIMD3<Double>, magnitude M: Double, rayon: Double = 0.05, tol: Double = 1.3)
        -> (p: SIMD3<Double>, mot: UInt32, M: Double)? {
        let mots = etoiles.contents().bindMemory(to: UInt32.self, capacity: nEtoiles * 2)
        let ray = rayons.contents().bindMemory(to: UInt8.self, capacity: 32768)
        var meilleur: (d: Double, p: SIMD3<Double>, mot: UInt32, M: Double)? = nil
        for f in 0..<nFeuilles {
            let c = centresF[f], h = Double(demiCotes[f])
            if abs(Double(c.x) - p.x) > h + rayon || abs(Double(c.y) - p.y) > h + rayon
                || abs(Double(c.z) - p.z) > h + rayon { continue }
            let d0 = Int(debuts[f])
            for r in 0..<Int(nombres[f]) {
                let lo = mots[2 * (d0 + r)], hi = mots[2 * (d0 + r) + 1]
                let x = lo & 0x1FFFF, y = (lo >> 17) | ((hi & 3) << 15), z = (hi >> 2) & 0x1FFFF
                let q = SIMD3<Float>(Float(x), Float(y), Float(z)) * Float(1 / 65535.5) - SIMD3<Float>(repeating: 1)
                let pf = c + q * demiCotes[f]
                let pd = SIMD3<Double>(Double(pf.x), Double(pf.y), Double(pf.z))
                let dd = length(pd - p)
                if dd >= rayon || dd >= (meilleur?.d ?? Double.infinity) { continue }
                var j = 0                                       // magnitude entière d'après le rang
                while j < 31 && Int(tables[32 * f + j]) <= r { j += 1 }
                let fr = (hi >> 19) & 15
                let m9: UInt32 = j >= 1 ? UInt32(16 * (3 + j)) + fr : (fr << 2) + 2
                let Mc = -14 + 0.0625 * Double(m9)
                if abs(Mc - M) >= tol { continue }
                let c6 = (hi >> 23) & 63
                let qm = UInt32(min(max(((Mc + 20) * 1000).rounded(), 0), 65535))
                let rc = UInt32(ray[Int((min(m9, 511) << 6) | c6)])
                meilleur = (dd, pd, qm | ((c6 * 4 + 2) << 16) | (rc << 24) | (((hi >> 29) & 1) << 31), Mc)
            }
        }
        return meilleur.map { (p: $0.p, mot: $0.mot, M: $0.M) }
    }
}

// Rayon du Soleil (pc) ; rayon de Schwarzschild « agrandi » d'un trou noir : un vrai trou de 10 masses solaires
// mesure 30 km, invisible à l'échelle du voyage ; on le montre comme s'il faisait 1e-5 AL par masse solaire
// (6 unités astronomiques pour 10 masses solaires), les proportions entre trous restant justes.
let RSOL_PC = 2.2546e-8
func rayonTrouNoir(_ masse: Double) -> Double { 1e-5 * max(masse, 1) * PC_PAR_AL }

// Taille à l'écran selon la masse (part de la largeur de l'écran, au moment de la contemplation)
//   étoile (0.12) : 1 masse solaire -> 12 % ; 20 masses solaires -> 25 % (diamètre du disque) ; entre les deux,
//   en puissance 0,25 ; × taille_etoiles (reglages.txt). Historique : 10 % en 0.8, 18 % en 0.9 à 0.11 ; le Soleil
//   paraissait trop petit en voyage parce que l'arrivée s'arrêtait trop tôt (corrigé en 0.12), pas à cause du 10 %.
//   trou noir : 6 masses solaires -> ombre de 2 % (petit au milieu de l'écran) ; 25 -> 10 % ; 37 -> 15 %
// 0.9 : la part est maintenant exacte (perspective : tangentes, et non angles proportionnels ; avant, 9 % de moins)
func fractionEtoile(_ masse: Double, _ taille: Double = 1) -> Double {
    min(max(0.12 * pow(max(masse, 0.05), 0.25), 0.06), 0.30) * min(max(taille, 0.2), 3)
}
func fractionOmbre(_ masse: Double) -> Double { min(max(0.02 * pow(max(masse, 1) / 6, 1.1), 0.012), 0.16) }
// style d'un trou noir : réglage forcé (1 actif, 2 calme, 3 dormant) ou, à 0, selon la masse :
// moins de 7,5 masses solaires : dormant (le vrai visage, lisse) ; jusqu'à 25 : calme ; au-delà : actif
func styleTrouNoir(_ masse: Double, _ reglage: Double) -> Int {
    let r = Int(reglage.rounded())
    if r >= 1 && r <= 3 { return r }
    return masse < 7.5 ? 3 : (masse < 25 ? 2 : 1)
}

// 0.15 (demande d'Alex) : compagnons d'une étoile (systèmes doubles et triples), lignes « + » de destinations.txt.
// Chacun est une étoile principale à part entière (tache, croix puis Roman, disque, couronne, reflet d'objectif).
struct Composante {
    let nom: String
    let rayon: Double             // rayons du Soleil
    let bv: Double
    let mv: Double                // magnitude absolue V
    let masse: Double             // masses solaires
    let a: Double                 // demi-grand axe (UA) : autour de l'étoile principale, ou du groupe serré qui précède
    let periode: Double           // jours (0 = inconnue)
    var vuePropre = 0.0           // sa distance d'arrivée si on la visitait seule (pc) : règle ses phases (x = d / vue)
    var serree = false            // assez proche pour être vue avec l'étoile principale (cadrage commun, orbite animée)
}

struct Destination {
    let nom: String
    let type: String
    var centre: SIMD3<Double>     // pc, repère galactique héliocentrique (0.12 : étoile posée sur son point du catalogue)
    let distanceAL: Double        // depuis le Soleil
    var vue: Double               // distance d'observation (pc) ; 0.15 : système serré : cadré en entier
    var rayon = 0.0               // étoile : rayon (rayons du Soleil ; 0 = inconnu)
    var bv = 0.65                 // étoile, ou compagnon d'un trou noir : indice de couleur B-V
    var mv = 99.0                 // étoile : magnitude absolue V (99 = inconnue)
    var masse = 0.0               // étoile ou trou noir : masse (masses solaires ; 0 = inconnue)
    var compagnon = ""            // trou noir : nature du compagnon
    var periode = 0.0             // trou noir : période de l'orbite du compagnon (jours)
    var motCatalogue: UInt32 = 0  // 0.12 : étoile retrouvée dans le catalogue : son mot (0 = pas retrouvée)
    var mCatalogue = 99.0         // 0.12 : et sa magnitude absolue dans le catalogue
    var composantes: [Composante] = []   // 0.15 : compagnons (systèmes doubles et triples)
    var vuePropre = 0.0           // 0.15 : distance d'arrivée de l'étoile principale seule (pc)
    var vueAuto = false           // 0.15 : distance de vue « auto » (sinon : celle du fichier, gardée telle quelle)

    // 0.15 : magnitude absolue de l'ensemble (pour retrouver le point du catalogue, qui porte la lumière de tous)
    var mvEnsemble: Double {
        guard !composantes.isEmpty, mv < 50 else { return mv }
        let f = composantes.reduce(pow(10, -0.4 * mv)) { $0 + pow(10, -0.4 * $1.mv) }
        return -2.5 * log10(f)
    }
    var estSysteme: Bool { type == "etoile" && !composantes.isEmpty }

    var libelle: String {
        switch type {
        case "etoile": return composantes.isEmpty ? "étoile" : (composantes.count == 1 ? "étoile double" : "étoile triple")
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

func lireDestinations(_ url: URL?, champ: Double = 60, taille: Double = 1) -> [Destination] {
    let champRad = min(max(champ, 10), 150) * Double.pi / 180
    // demi-angle sous lequel un objet occupe la part f de la largeur de l'écran (champ horizontal)
    func demiAngle(_ f: Double) -> Double { atan(f * tan(0.5 * champRad)) }
    guard let url = url, let s = try? String(contentsOf: url, encoding: .utf8) else { return [] }
    var out: [Destination] = []
    for ligne0 in s.components(separatedBy: .newlines) where !ligne0.hasPrefix("#") {
        let ligne = ligne0.trimmingCharacters(in: .whitespaces)
        // 0.15 : « + nom ; rayon ; B-V ; magnitude absolue ; masse ; demi-grand axe (UA) ; période (jours) » :
        // compagnon de l'étoile de la ligne d'avant (3 étoiles au plus en tout)
        if ligne.hasPrefix("+") {
            let c = ligne.dropFirst().split(separator: ";").map { $0.trimmingCharacters(in: .whitespaces) }
            func nb(_ i: Int) -> Double? { i < c.count ? Double(c[i].replacingOccurrences(of: ",", with: ".")) : nil }
            guard var d = out.last, d.type == "etoile", d.rayon > 0, d.composantes.count < 2, c.count >= 6,
                  let R = nb(1), let bv = nb(2), let M = nb(3), let m = nb(4), let a = nb(5), R > 0, a > 0 else { continue }
            var k = Composante(nom: c[0], rayon: R, bv: bv, mv: M, masse: m, a: a, periode: nb(6) ?? 0)
            k.vuePropre = R * RSOL_PC / sin(demiAngle(fractionEtoile(m, taille)))
            // serré : à moins de 40 rayons de l'étoile principale (Spica, Algol A-B, Capella) ; sinon c'est un point
            // brillant à côté (Alpha du Centaure B, Sirius B, Algol C), qu'on ne cadre pas
            k.serree = a * 215.032 < 40 * d.rayon
            d.composantes.append(k)
            // cadrage d'un système serré : tout le groupe dans 40 % de la largeur (au moins la vue de l'étoile seule)
            if d.vueAuto && d.composantes.contains(where: { $0.serree }) {
                d.vue = max(d.vuePropre, etendueSysteme(d) * RSOL_PC / sin(demiAngle(0.40 * min(max(taille, 0.2), 3))))
            }
            out[out.count - 1] = d
            continue
        }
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
            vue = rayon * RSOL_PC / sin(demiAngle(fractionEtoile(masse, taille)))
        } else if type == "etoile" && rayon > 0 { vue = 9 * rayon * RSOL_PC }
        else if type == "trou_noir" {
            vue = 2.598 / sin(demiAngle(fractionOmbre(masse))) * rayonTrouNoir(masse)
        } else { vue = PC_PAR_AL }
        let a = ad * 15 * .pi / 180, d = de * .pi / 180
        let u = SIMD3(cos(d) * cos(a), cos(d) * sin(a), sin(d))
        var nouvelle = Destination(nom: c[0], type: type, centre: A_G * u * (dist * PC_PAR_AL), distanceAL: dist, vue: vue,
                                   rayon: rayon, bv: bv, mv: mv, masse: masse, compagnon: comp, periode: per)
        nouvelle.vuePropre = vue
        nouvelle.vueAuto = nombre(5) == nil
        out.append(nouvelle)
    }
    return out
}

// 0.15 : orbites d'un système (cercles), en rayons du Soleil. Le premier compagnon tourne autour de l'étoile
// principale, le second autour du groupe des deux premiers (Algol C autour d'Algol A-B) ; chaque orbite est
// partagée selon les masses (barycentre). Le centre du système est le barycentre du groupe serré.
// Renvoie, pour l'étoile principale puis chaque compagnon, sa position par rapport à ce centre (rayons du Soleil),
// la direction de chaque compagnon (vecteur unité, du groupe qui le précède vers lui) étant donnée.
func positionsSysteme(_ d: Destination, directions: [SIMD3<Double>]) -> [SIMD3<Double>] {
    var pos: [SIMD3<Double>] = [.zero]
    var masses = [max(d.masse, 0.1)]
    for (k, c) in d.composantes.enumerated() {
        let mg = masses.reduce(0, +), mc = max(c.masse, 0.05)
        var g = SIMD3<Double>()                                   // barycentre du groupe déjà placé
        for (p, m) in zip(pos, masses) { g += p * m }
        g /= mg
        let r = c.a * 215.032 * (k < directions.count ? directions[k] : SIMD3<Double>(1, 0, 0))   // groupe -> compagnon
        for j in pos.indices { pos[j] -= r * (mc / (mg + mc)) }  // le groupe recule, le compagnon avance
        pos.append(g + r * (mg / (mg + mc)))
        masses.append(mc)
    }
    // centre : barycentre du groupe serré (l'étoile principale et ses compagnons serrés)
    var gs = SIMD3<Double>(), ms = 0.0
    for (j, p) in pos.enumerated() where j == 0 || d.composantes[j - 1].serree { gs += p * masses[j]; ms += masses[j] }
    gs /= max(ms, 1e-9)
    return pos.map { $0 - gs }
}

// 0.15 : rayon (rayons du Soleil) du cercle qui contient le groupe serré, autour de son centre, quelle que soit la
// position sur les orbites (majoré : distance au centre la plus grande possible + rayon de l'étoile)
func etendueSysteme(_ d: Destination) -> Double {
    var e = d.rayon
    var masseGroupe = max(d.masse, 0.1), rayonGroupe = 0.0       // le groupe serré grandit compagnon par compagnon
    for c in d.composantes where c.serree {
        let mc = max(c.masse, 0.05), a = c.a * 215.032
        let rg = a * mc / (masseGroupe + mc), rc = a * masseGroupe / (masseGroupe + mc)
        rayonGroupe += rg
        e = max(e + rg, rc + c.rayon, rayonGroupe + d.rayon)
        masseGroupe += mc
    }
    return e
}
