// GaiaVoyage — choix des voyages, profil de vitesse, caméra et annonces.
//
// Cycle : contemplation (on tourne lentement autour de l'objet) -> virage (on se tourne vers le suivant)
//         -> voyage (accélération, croisière, freinage) -> contemplation à l'arrivée -> …
// Touche V : traversée du catalogue dans sa plus grande largeur : bord A -> Soleil -> bord B -> Soleil -> bord A…
//            (demi-tour aux bords ; près du Soleil on passe à 0,5 AL, sans s'arrêter), jusqu'à une autre commande.
//
// Profil de vitesse (0.2) : d = distance à l'extrémité la plus proche (départ ou arrivée)
//   L = v0 + k × d      (v0 = 0,7 AL/s, k = 0,46 par seconde : croissance rapide au début)
//   v = L / (1 + L / vmax)   (vmax = 275 AL/s : la vitesse augmente de moins en moins vite, sans jamais l'atteindre)
// Obtenu : 5 AL/s vers 5 s, 50 AL/s vers 11 s, 100 AL/s vers 13,5 s, 200 AL/s vers 21 s ; un long voyage passe
// l'essentiel de son temps entre 200 et 265 AL/s. Le freinage est le symétrique exact de l'accélération.
// 0.7 : on s'approche des étoiles à quelques rayons (et des trous noirs à 30 rayons) : sous 0,1 AL, k triple
// progressivement (×3 sous 0,0001 AL) : la dernière approche reste un « zoom » d'une quinzaine de secondes.
// 0.9 : au départ, on saute tout de suite à 0,7 AL/s (avant : départ doux, une dizaine de secondes près d'une
// étoile) ; la suite de la rampe et l'arrivée en douceur ne changent pas.
// Touches S, N, T (0.9) : étoiles nommées, nébuleuses et amas, trous noirs, chacun à son tour (ordre de
// destinations.txt). Touche R : nouveau parcours au hasard, à partir d'ici.
// 0.15 (demandes d'Alex) : S et T partent de 25 AL et font tout le voyage d'approche (croix, Roman, couronne) ;
// l'arrivée vers une étoile est ralentie sur ses trois dernières décades de distance (ralenti_etoiles, 0,25 :
// quatre fois moins vite au bout), pour que chaque phase dure quelques secondes ; systèmes doubles et triples.
// 0.20 (demandes d'Alex) : trajectoires en arc (un seul arc, jamais de S), caméra dans l'axe de la trajectoire et
// inclinée dans les virages comme un avion ; parcours imposés pour le tournage de vidéos (Tournage.swift).
import Foundation
import simd

// 0.20 : arc de Bézier du second degré entre le départ S et l'arrivée E (point de contrôle C). Une parabole n'a pas de
// point d'inflexion : un seul arc, jamais de S. Écrit depuis l'arrivée, B(w) = E + w² a + 2 w (1 - w) b (a = S - E,
// b = C - E ; w = 1 au départ, 0 à l'arrivée) : toute la précision reste tout près d'une étoile (w minuscule).
// Longueur par Gauss-Legendre à 8 points sur 64 tronçons, puis Newton : la distance qui reste donne le point.
struct Arc {
    let E, a, b: SIMD3<Double>
    let longueur: Double
    private let table: [Double]                    // longueur restante aux nœuds w = k / 64
    private static let gx: [Double] = [0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363]
    private static let gw: [Double] = [0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763]

    init(S: SIMD3<Double>, C: SIMD3<Double>, E: SIMD3<Double>) {
        self.E = E
        let a = S - E, b = C - E
        self.a = a; self.b = b
        var t = [Double](repeating: 0, count: 65)
        for k in 0..<64 { t[k + 1] = t[k] + Arc.integrale(a, b, Double(k) / 64, Double(k + 1) / 64) }
        table = t
        longueur = t[64]
    }

    private static func derivee(_ a: SIMD3<Double>, _ b: SIMD3<Double>, _ w: Double) -> SIMD3<Double> {
        let x: Double = 2 * w, y: Double = 2 - 4 * w
        return x * a + y * b                        // dB/dw (dirigée vers le départ)
    }
    private static func integrale(_ a: SIMD3<Double>, _ b: SIMD3<Double>, _ w0: Double, _ w1: Double) -> Double {
        let m = 0.5 * (w0 + w1), h = 0.5 * (w1 - w0)
        var x = 0.0
        for i in 0..<4 {
            x += gw[i] * (length(derivee(a, b, m - h * gx[i])) + length(derivee(a, b, m + h * gx[i])))
        }
        return x * h
    }
    // longueur de l'arc entre l'arrivée et w
    func reste(_ w: Double) -> Double {
        let x = min(max(w, 0), 1), k = min(Int(x * 64), 63)
        return table[k] + Arc.integrale(a, b, Double(k) / 64, x)
    }
    // w où il reste « reste » (pc) jusqu'à l'arrivée
    func w(reste: Double) -> Double {
        guard reste > 0 else { return 0 }
        if reste >= longueur { return 1 }
        var lo = 0, hi = 64
        while hi - lo > 1 { let m = (lo + hi) / 2; if table[m] <= reste { lo = m } else { hi = m } }
        let w0 = Double(lo) / 64, w1 = Double(lo + 1) / 64, L0 = table[lo], dL = table[lo + 1] - L0
        var w = dL > 0 ? w0 + (reste - L0) / dL / 64 : w0
        for _ in 0..<3 {
            let d = length(Arc.derivee(a, b, w))
            guard d > 0 else { break }
            w = min(max(w - (L0 + Arc.integrale(a, b, w0, w) - reste) / d, w0), w1)
        }
        return w
    }
    // point, direction du mouvement T, vecteur courbure K (vers le centre du virage, en 1/pc)
    func etat(_ w: Double) -> (p: SIMD3<Double>, T: SIMD3<Double>, K: SIMD3<Double>) {
        let d = Arc.derivee(a, b, w), l = length(d)
        let dd: SIMD3<Double> = 2 * a - 4 * b      // d²B/dw² (constante)
        let x: Double = w * w, y: Double = 2 * w * (1 - w)
        let p = E + x * a + y * b
        guard l > 0 else { return (p, SIMD3<Double>(1, 0, 0), SIMD3<Double>()) }
        let u = d / l
        return (p, -u, (dd - dot(dd, u) * u) / (l * l))
    }
    // plus petite distance entre l'arc et le point X (pc) : 4 096 points, puis recherche par tiers autour du meilleur
    func distanceMin(_ X: SIMD3<Double>) -> Double {
        var m = Double.infinity, km = 0
        for k in 0...4096 {
            let d = length(etat(Double(k) / 4096).p - X)
            if d < m { m = d; km = k }
        }
        var a = Double(max(km - 1, 0)) / 4096, b = Double(min(km + 1, 4096)) / 4096
        for _ in 0..<80 {
            let c = a + (b - a) / 3, e = b - (b - a) / 3
            if length(etat(c).p - X) < length(etat(e).p - X) { b = e } else { a = c }
        }
        return min(m, length(etat(0.5 * (a + b)).p - X))
    }
}

// 0.20 : nombres pseudo-aléatoires à graine fixe (SplitMix64) : un parcours du tournage refait la même vidéo
struct Alea {
    private var x: UInt64
    init(graine: UInt64) { x = graine }
    mutating func suivant() -> Double {             // [0, 1[
        x &+= 0x9E3779B97F4A7C15
        var z = x
        z = (z ^ (z >> 30)) &* 0xBF58476D1CE4E5B9
        z = (z ^ (z >> 27)) &* 0x94D049BB133111EB
        z ^= z >> 31
        return Double(z >> 11) * (1.0 / 9007199254740992.0)
    }
}

struct Camera {
    var pos: SIMD3<Double>
    var droite: SIMD3<Double>, haut: SIMD3<Double>, avant: SIMD3<Double>
}

private let NORD = SIMD3<Double>(0, 0, 1)        // pôle nord galactique : la Voie lactée reste horizontale

private func base(_ avant: SIMD3<Double>, _ droitePrec: SIMD3<Double>) -> (SIMD3<Double>, SIMD3<Double>) {
    var d = cross(avant, NORD)
    if length(d) < 1e-4 { d = droitePrec - dot(droitePrec, avant) * avant }   // regard vers un pôle
    d = normalize(d)
    return (d, cross(d, avant))
}

private func lisse(_ x: Double) -> Double {      // 0 -> 1 avec départ et arrivée en douceur
    let t = min(max(x, 0), 1); return t * t * t * (t * (t * 6 - 15) + 10)
}

final class Voyage {
    enum Phase { case contemplation, virage, voyage }

    var dest: [Destination]
    var r: Reglages
    var modelees: Set<String> = []               // nébuleuses dessinées en volume (nebuleuses.bin)
    private(set) var phase = Phase.contemplation
    private(set) var ici = 0, suivante = 0
    private var t = 0.0                           // temps écoulé dans la phase
    private var cam: Camera
    private var recents: [Int] = []
    var saut = false                              // vrai après un déplacement instantané (pas de flou)

    // contemplation : rotation autour de l'objet
    private var orbiteDepart = SIMD3<Double>(), orbiteAxe = SIMD3<Double>(), orbiteAngle = 0.0
    private var orbiteSens = 1.0                  // r36 : 1 ou -1 (voir regard)
    // trous noirs : normale du disque, choisie à l'approche pour qu'on le voie presque par la tranche (10° au-dessus)
    private(set) var normalesDisque: [Int: SIMD3<Double>] = [:]
    // virage
    private var avant0 = SIMD3<Double>(), avant1 = SIMD3<Double>()
    private var axeVirage = SIMD3<Double>(0, 0, 1)     // axe de rotation, fixé au début du virage
    // voyage (0.20 : le long d'un arc)
    private var arc = Arc(S: SIMD3<Double>(), C: SIMD3<Double>(), E: SIMD3<Double>())
    private var arcPret = false                   // arc préparé au début du virage (on se tourne vers son départ)
    private var alphaArc = 0.0                    // écart à la ligne droite au départ (rad)
    private var omegaPic = 0.0, roulisMax = 0.0   // vitesse de virage la plus forte (rad/s) ; roulis alors (rad)
    private var droiteBase = SIMD3<Double>(0, -1, 0)   // droite de la caméra sans le roulis
    private var alea = Alea(graine: UInt64.random(in: 0...UInt64.max))
    private var longueur = 0.0, s = 0.0
    private(set) var vitesse = 0.0                // pc/s
    private var v0a = 0.0, v0b = 0.0              // vitesses de départ et d'arrivée (pc/s)
    private var arretVoyage = 0.0                 // 0.12 : distance d'arrêt devant la destination (pc)
    private var dureeIci = 20.0                   // durée de la contemplation en cours
    // traversée (touche V)
    private(set) var traverseeActive = false
    private var etapesT: [Int] = []               // bord A, Soleil, bord B, Soleil
    private var etapeT = 0
    private var pointSoleil = SIMD3<Double>()     // on passe à 0,5 AL du Soleil, sans le traverser
    private var sansArret = false                 // arrivée sans s'arrêter (traversée : passage près du Soleil)
    // 0.15 : touches S et T : voyage depuis 25 AL (enSaut), puis contemplation de la durée demandée
    private var enSaut = false, dureeArrivee: Double? = nil
    // 0.15 : systèmes : plan des orbites et direction des compagnons lointains, fixés à l'approche
    private var plansOrbite: [Int: (e1: SIMD3<Double>, e2: SIMD3<Double>, loin: SIMD3<Double>, loin2: SIMD3<Double>)] = [:]
    // 0.20 : tournage (parcours imposés, Tournage.swift)
    private(set) var survol = -1                  // étoile frôlée en route : étoile principale pendant le passage
    private var sF = -1.0, vF = 0.0, dSurvol = 0.0   // où l'on passe près d'elle (pc parcourus), vitesse (pc/s), distance (pc)
    private(set) var fini = false                 // parcours terminé (sa contemplation finale est faite)
    private var scenario = false
    private var orbiteVitesse: Double? = nil      // rotation constante (°/s, sans rampe) ; sinon 1,5°/s en douceur

    init(destinations: [Destination], reglages: Reglages) {
        dest = destinations.isEmpty
            ? [Destination(nom: "Soleil", type: "etoile", centre: .zero, distanceAL: 0, vue: 0.3 * PC_PAR_AL)]
            : destinations
        r = reglages
        cam = Camera(pos: .zero, droite: SIMD3(0, -1, 0), haut: NORD, avant: SIMD3(1, 0, 0))
        droiteBase = cam.droite
        let departs = dest.indices.filter { dest[$0].type != "extremite" }
        ici = departs.randomElement() ?? 0
        arriverA(ici, depuis: nil)
    }

    // Place la caméra à la distance de vue, du côté d'où l'on vient (ou du côté du Soleil au départ).
    private func arriverA(_ i: Int, depuis p: SIMD3<Double>?) {
        let d = dest[i]
        if p == nil { cam.pos = d.centre - regard(i, depuis: .zero) * d.vue; saut = true }
        commencerContemplation(i)
    }

    private static func nebuleuse(_ d: Destination) -> Bool { d.type.hasPrefix("nebuleuse") || d.type == "reste_supernova" }

    // r36 : une nébuleuse se regarde du côté de la Terre, d'où sa forme est connue (de travers, la Tête de Cheval n'en est plus une).
    // Direction du regard à l'arrivée, en venant de S : à 12° de la ligne de la Terre, du côté d'où l'on vient ; l'orbite (orbiteSens)
    // passe ensuite par cette ligne. Autres destinations : droit devant, comme avant.
    private func regard(_ i: Int, depuis S: SIMD3<Double>) -> SIMD3<Double> {
        let d = dest[i]
        var cote = S - d.centre
        if length(cote) < 1e-12 { cote = SIMD3(0.3, -0.5, 0.2) }
        let c = -normalize(cote)
        orbiteSens = 1
        guard Voyage.nebuleuse(d) else { return c }
        let w = normalize(d.centre), axe = normalize(NORD - dot(NORD, w) * w), q = dot(c, cross(axe, w))
        orbiteSens = (abs(q) < 0.1 ? alea.suivant() < 0.5 : q > 0) ? -1 : 1
        return simd_quatd(angle: -12 * .pi / 180 * orbiteSens, axis: axe).act(w)
    }

    private func commencerContemplation(_ i: Int, duree: Double? = nil) {
        if plansOrbite[i] == nil { fixerPlanOrbite(i) }
        ici = i; phase = .contemplation; t = 0; orbiteAngle = 0; enSaut = false; dureeArrivee = nil
        dureeIci = duree ?? r.dureeContemplation
        orbiteDepart = cam.pos - dest[i].centre
        let o = normalize(orbiteDepart)
        var axe = NORD - dot(NORD, o) * o                // axe perpendiculaire au rayon, proche du nord
        if length(axe) < 1e-3 {
            let x = SIMD3<Double>(1, 0, 0)
            axe = x - dot(x, o) * o
        }
        orbiteAxe = normalize(axe)
        if dest[i].type == "trou_noir" {                 // trou noir : on tourne dans le plan du disque (10° au-dessus)
            let n = normaleDisque(i)
            if abs(dot(n, o)) < 0.9 { orbiteAxe = n }
        }
        viser(dest[i].centre)
        recents.append(i); if recents.count > 6 { recents.removeFirst() }
    }

    // Normale du disque d'un trou noir : fixée à la première visite (ou au premier regard), de sorte que la caméra,
    // là où elle se trouve, le voie de 10° au-dessus de son plan, et qu'il paraisse à peu près horizontal.
    func normaleDisque(_ i: Int) -> SIMD3<Double> {
        if let n = normalesDisque[i] { return n }
        var o = cam.pos - dest[i].centre
        if length(o) < 1e-12 { o = SIMD3(0.3, -0.5, 0.2) }
        o = normalize(o)
        var w = NORD - dot(NORD, o) * o
        if length(w) < 1e-3 { w = SIMD3(1, 0, 0) - o.x * o }
        let n = normalize(0.1736 * o + 0.9848 * normalize(w))            // sin 10°, cos 10°
        normalesDisque[i] = n
        return n
    }

    // 0.15 : plan des orbites d'un système, vu à 20° de la tranche depuis le côté d'arrivée : les étoiles serrées
    // passent l'une devant l'autre (éclipses partielles, comme celles d'Algol). Compagnons lointains (Alpha du
    // Centaure B, Sirius B, Algol C) : immobiles, derrière l'étoile, à 12° de la ligne de visée, du côté que la
    // rotation de la contemplation amène vers le centre de l'image : on les voit passer derrière elle.
    private func fixerPlanOrbite(_ i: Int, depuis p: SIMD3<Double>? = nil) {     // 0.20 : vu du point d'arrivée
        guard dest[i].estSysteme else { return }
        var o = (p ?? cam.pos) - dest[i].centre
        if length(o) < 1e-12 { o = SIMD3(0.3, -0.5, 0.2) }
        o = normalize(o)
        var w = NORD - dot(NORD, o) * o
        if length(w) < 1e-3 { w = SIMD3(1, 0, 0) - o.x * o }
        w = normalize(w)
        let n = normalize(0.342 * o + 0.940 * w)                          // sin 20°, cos 20°
        let e2 = normalize(-o + 0.342 * n)                                // vers l'arrière, dans le plan
        let e1 = cross(e2, n)
        let cote = normalize(cross(w, o))                                 // sens où la contemplation fait tourner
        let loin = normalize(-o * cos(0.21) - cote * sin(0.21))           // 12°
        let loin2 = normalize(-o * cos(0.21) - cote * sin(0.21) + w * 0.12)   // un second : un peu au-dessus
        plansOrbite[i] = (e1, e2, loin, loin2)
    }

    // 0.15 : positions (pc) de l'étoile principale puis de ses compagnons, à l'instant temps (s). Orbites serrées
    // accélérées : un tour en 60 + 40 log10(période en jours) secondes (Spica 84 s, Algol 78 s, Capella 141 s).
    func positionsEtoiles(_ i: Int, temps: Double) -> [SIMD3<Double>] {
        let d = dest[i]
        guard d.estSysteme else { return [d.centre] }
        if plansOrbite[i] == nil { fixerPlanOrbite(i) }
        guard let pl = plansOrbite[i] else { return [d.centre] }
        var dirs: [SIMD3<Double>] = []
        var nLoin = 0
        for (k, c) in d.composantes.enumerated() {
            if c.serree {
                let g = (Double(i) * 0.618 + Double(k) * 0.37).truncatingRemainder(dividingBy: 1)
                let tour = 60 + 40 * log10(max(c.periode, 1))
                let a = 2 * Double.pi * (g + temps / tour)
                dirs.append(cos(a) * pl.e1 + sin(a) * pl.e2)
            } else {
                dirs.append(nLoin == 0 ? pl.loin : pl.loin2)
                nLoin += 1
            }
        }
        return positionsSysteme(d, directions: dirs).map { d.centre + $0 * RSOL_PC }
    }

    private func viser(_ p: SIMD3<Double>) {
        let a = p - cam.pos
        guard length(a) > 1e-12 else { return }
        cam.avant = normalize(a)
        (cam.droite, cam.haut) = base(cam.avant, droiteBase)
        droiteBase = cam.droite
    }

    // 0.20 : roulis (phi > 0 : la caméra penche vers la droite, comme un avion qui tourne à droite)
    private func rouler(_ phi: Double) {
        guard phi != 0 else { return }
        let c = cos(phi), sn = sin(phi), d = cam.droite, h = cam.haut
        cam.droite = c * d - sn * h
        cam.haut = c * h + sn * d
    }

    // 0.13 (demande d'Alex) : tirage par séries (un « sac ») : sur une série, poids_etoiles étoiles, poids_ciel_profond
    // nébuleuses ou amas, poids_trous_noirs trous noirs, poids_systemes étoiles doubles ou systèmes triples, dans un
    // ordre au hasard ; la série épuisée, on en refait une. Les trous noirs reviennent ainsi moins souvent et jamais
    // en rafale. Dans un genre, la destination est tirée comme avant (ni trop près, ni récente ; au-delà de 6 000 AL,
    // moins souvent). Un genre sans destination possible passe son tour (une étoile à la place). 0.15 : systèmes =
    // étoiles qui ont des compagnons (lignes « + » de destinations.txt).
    private var sac: [Int] = []
    private func genre(_ d: Destination) -> Int {
        if d.estSysteme { return 3 }                         // 0.15 : étoiles doubles et triples
        switch d.type {
        case "etoile": return 0
        case "trou_noir": return 2
        case "double", "triple", "systeme": return 3
        default: return 1                                    // nébuleuses, amas, restes de supernova
        }
    }

    private func choisirSuivante() -> Int {
        var poids = [Double](repeating: 0, count: dest.count)
        for i in dest.indices where i != ici && !recents.contains(i) && dest[i].type != "extremite" {
            let dAL = length(dest[i].centre - cam.pos) / PC_PAR_AL
            if dAL < 20 { continue }                         // trop près : même région
            poids[i] = dAL > 6000 ? (r.lointains > 0 ? 0.25 : 0) : 1   // au-delà : hors de la zone bien connue
            if dest[i].type == "trou_noir" && r.trousNoirs <= 0 { poids[i] = 0 }
            let c = dest[i].centre, q = c - cam.pos          // r36 : jamais une nébuleuse par l'arrière
            if Voyage.nebuleuse(dest[i]) && dot(q, c) < -0.17 * length(q) * length(c) { poids[i] = 0 }
        }
        var parGenre = [Double](repeating: 0, count: 4)
        for i in poids.indices { parGenre[genre(dest[i])] += poids[i] }
        let quotas = [r.poidsEtoiles, r.poidsCielProfond, r.poidsTrousNoirs, r.poidsSystemes]
            .map { max(Int($0.rounded()), 0) }
        var g = -1
        for _ in 0..<2 {                                     // la série en cours, puis au plus une neuve
            while !sac.isEmpty {
                var k = sac.removeFirst()
                if k == 3 && parGenre[3] <= 0 { k = 0 }      // pas encore de systèmes : une étoile à la place
                if parGenre[k] > 0 { g = k; break }
            }
            if g >= 0 { break }
            sac = quotas.enumerated().flatMap { Array(repeating: $0.offset, count: $0.element) }.shuffled()
            if sac.isEmpty { break }
        }
        if g >= 0 { for i in poids.indices where genre(dest[i]) != g { poids[i] = 0 } }
        let total = poids.reduce(0, +)
        guard total > 0 else { return (ici + 1) % dest.count }
        var x = Double.random(in: 0..<total)
        for i in poids.indices { x -= poids[i]; if x < 0 { return i } }
        return poids.lastIndex { $0 > 0 } ?? 0
    }

    // Flèche droite : passer tout de suite à l'étape suivante (et quitter la traversée)
    func passer() {
        traverseeActive = false
        switch phase {
        case .contemplation: t = dureeIci
        case .virage, .voyage:
            let d = dest[suivante]
            cam.pos = d.centre - regard(suivante, depuis: cam.pos) * d.vue
            saut = true; vitesse = 0; arcPret = false
            commencerContemplation(suivante)
        }
    }

    // Touches S, N, T (0.9) : saut direct vers l'étoile nommée, la nébuleuse ou l'amas, le trou noir suivant
    // (dans l'ordre de destinations.txt ; si l'on est déjà sur l'un d'eux, on passe au suivant), contemplation
    // (12 s pour N, 20 s sinon), puis les voyages au hasard reprennent.
    private var curseurs: [String: Int] = [:]
    private static let nebuleusesEtAmas: Set<String> = ["nebuleuse_emission", "nebuleuse_planetaire", "nebuleuse_sombre",
                                                        "reste_supernova", "amas_ouvert", "amas_globulaire"]

    @discardableResult
    func allerSuivant(_ famille: String) -> String? {
        let liste: [Int]
        switch famille {
        case "s": liste = dest.indices.filter { dest[$0].type == "etoile" }
        case "n": liste = dest.indices.filter { Voyage.nebuleusesEtAmas.contains(dest[$0].type) }
        default:  liste = dest.indices.filter { dest[$0].type == "trou_noir" }
        }
        guard !liste.isEmpty else { return nil }
        let ref = enSaut ? suivante : ici                    // 0.15 : pendant l'approche d'un saut, depuis sa cible
        let k = liste.firstIndex(of: ref).map { ($0 + 1) % liste.count } ?? (((curseurs[famille] ?? -1) + 1) % liste.count)
        curseurs[famille] = k
        sauterVers(liste[k], duree: famille == "n" ? 12 : 20)
        return dest[liste[k]].nom
    }

    private func sauterVers(_ i: Int, duree: Double) {
        traverseeActive = false
        let d = dest[i]
        var cote = cam.pos - d.centre
        if length(cote) < 1e-12 { cote = SIMD3(0.3, -0.5, 0.2) }
        // 0.15 (demande d'Alex) : étoiles (S) et trous noirs (T) : on part de 25 AL et on y va ; l'approche complète
        // se voit (croix, Roman, couronne). Nébuleuses et amas (N) : saut direct, comme avant.
        if d.type == "etoile" || d.type == "trou_noir" {
            cam.pos = d.centre + normalize(cote) * max(25 * PC_PAR_AL, 3 * d.vue)
            saut = true; vitesse = 0
            if d.type == "trou_noir" { normalesDisque[i] = nil }
            plansOrbite[i] = nil
            suivante = i; enSaut = true; dureeArrivee = duree; arcPret = false
            commencerVoyage()                                    // regard tourné vers elle d'emblée
            return
        }
        cam.pos = d.centre - regard(i, depuis: cam.pos) * d.vue
        saut = true; vitesse = 0
        commencerContemplation(i, duree: duree)
    }

    // Touche R (0.9) : fin de la traversée ou du tour de rôle, et nouveau parcours au hasard à partir d'ici
    func recommencer() {
        traverseeActive = false; sansArret = false
        recents.removeAll(); curseurs.removeAll()
        recents.append(ici)
        suivante = choisirSuivante()
        commencerVirage()
    }

    // Étape en cours, pour le journal de l'app de test
    func etape() -> String {
        switch phase {
        case .contemplation: return "contemplation : " + dest[ici].nom
        case .virage: return "virage vers " + dest[suivante].nom
        case .voyage: return (traverseeActive ? "traversée : " : "voyage : ") + dest[ici].nom + " -> " + dest[suivante].nom
        }
    }

    func avance(_ dt: Double) {
        t += dt
        switch phase {
        case .contemplation:
            if fini { return }
            // vitesse de rotation 1,5°/s, qui démarre et s'arrête en douceur (3 s) ; tournage : constante
            if let ov = orbiteVitesse {
                orbiteAngle += ov * .pi / 180 * dt
            } else {
                let rampe = min(lisse(t / 3), lisse((dureeIci - t) / 3))
                orbiteAngle += 1.5 * .pi / 180 * rampe * dt * orbiteSens
            }
            let q = simd_quatd(angle: orbiteAngle, axis: orbiteAxe)
            cam.pos = dest[ici].centre + q.act(orbiteDepart)
            viser(dest[ici].centre)
            if t >= dureeIci {
                if scenario { fini = true; return }
                suivante = choisirSuivante()
                commencerVirage()
            }
        case .virage:
            let x = lisse(t / max(r.dureeVirage, 0.1))
            // interpolation sphérique de la direction du regard
            let c = min(max(dot(avant0, avant1), -1), 1), ang = acos(c)
            cam.avant = ang < 1e-6 ? avant1 : simd_quatd(angle: ang * x, axis: axeVirage).act(avant0)
            (cam.droite, cam.haut) = base(cam.avant, droiteBase)
            droiteBase = cam.droite
            if t >= r.dureeVirage { commencerVoyage() }
        case .voyage:
            let rampe = 1.0                                   // 0.9 : vitesse de départ prise tout de suite
            let rf = 0.75 * v0b                               // dernier tronçon : arrêt en douceur (≈ 1,5 s)
            // 0.15 : vers une étoile, approche ralentie sur les 3 dernières décades de distance (en distances
            // d'arrivée) : × ralenti_etoiles au bout ; chaque phase (Roman, transition, couronne) dure ainsi 4 à 9 s
            let lent = (dest[suivante].type == "etoile" && !traverseeActive && arretVoyage > 0)
                       ? min(max(r.ralentiEtoiles, 0.05), 1) : 1
            for _ in 0..<4 {                                  // 4 sous-pas : intégration stable
                let h = dt / 4, reste = longueur - s
                let arret = sansArret ? 1 : sqrt(min(reste / max(rf, 1e-9), 1))
                var fa = 1.0
                if lent < 1 { fa = lent + (1 - lent) * lisse(log10((reste + arretVoyage) / arretVoyage) / 3) }
                var v = min(profil(s, v0a), profil(reste, v0b) * fa)
                if sF >= 0 { v = min(v, profil(abs(s - sF), vF)) }      // 0.20 : étoile frôlée (tournage)
                vitesse = v * arret * rampe
                s = min(s + vitesse * h, longueur)
            }
            // 0.20 : le long de l'arc, regard dans l'axe ; roulis selon la vitesse de virage (vitesse × courbure vers la
            // droite), le plus fort réglé à inclinaison × écart de l'arc : nul au repos, il suit l'accélération
            let e = arc.etat(arc.w(reste: longueur - s))
            cam.pos = e.p
            cam.avant = e.T
            (cam.droite, cam.haut) = base(e.T, droiteBase)
            droiteBase = cam.droite
            if omegaPic > 0 { rouler(roulisMax * min(max(vitesse * dot(e.K, cam.droite) / omegaPic, -1.2), 1.2)) }
            // 0.12 : on s'arrête à un millième de la distance de vue près. Avant : à 1e-7 de la longueur du voyage
            // (6 UA pour 1 000 AL) : devant une étoile, le voyage finissait plusieurs fois trop loin, d'où une étoile
            // minuscule à l'arrivée, alors que la touche S la montrait à la bonne taille.
            let tolerance = arretVoyage > 0 ? min(max(1e-7 * longueur, 1e-6), 1e-3 * arretVoyage) : max(1e-7 * longueur, 1e-6)
            if longueur - s < tolerance {
                vitesse = 0
                if traverseeActive {
                    etapeSuivante()
                } else if length(cam.pos - dest[suivante].centre) < 0.5 * dest[suivante].vue {
                    // traversée arrêtée en route vers un bord : rien à contempler là, on repart ailleurs
                    ici = suivante; suivante = choisirSuivante()
                    commencerVirage()
                } else {
                    let duree = dureeArrivee; dureeArrivee = nil
                    commencerContemplation(suivante, duree: duree)
                }
            }
        }
    }

    // 0.20 (demande d'Alex) : arc du prochain voyage, depuis la position actuelle. Écart alpha à la ligne droite, au
    // départ et à l'arrivée, tiré entre la moitié et la totalité de arc_max ; virage surtout à gauche ou à droite (un
    // peu vers le haut ou le bas, 25° au plus) ; tangente d'arrivée dirigée vers la destination : on arrive en la
    // regardant, à sa distance de vue. Traversée : ligne droite (on frôle le Soleil). Tournage : l'arc peut passer
    // près d'une étoile (preparerArcSurvol).
    private func preparerArc() {
        let d = dest[suivante]
        var cible = d.centre, arret = d.vue
        if traverseeActive { cible = d.type == "extremite" ? d.centre : pointSoleil; arret = 0 }
        let S = cam.pos
        var u = cible - S
        let dist = length(u)
        u = dist > 1e-12 ? u / dist : cam.avant
        arcPret = true; arretVoyage = arret; sF = -1
        if dist <= arret {                                    // déjà à la distance de vue : un arc minuscule
            arc = Arc(S: S, C: S + 0.5e-12 * u, E: S + 1e-12 * u); alphaArc = 0
            return
        }
        if survol >= 0 && !traverseeActive { preparerArcSurvol(S, cible, arret); return }
        if !traverseeActive && !scenario {                    // r36 : le regard d'arrivée est donné pour une nébuleuse : l'arc s'y plie
            let t1 = regard(suivante, depuis: S), E = cible - arret * t1, corde = E - S, L = length(corde)
            let co = L > 1e-12 ? min(max(dot(corde, t1) / L, -1), 1) : 1
            if Voyage.nebuleuse(d) && co > -0.17 {
                arc = Arc(S: S, C: E - (0.5 * L / max(co, 0.5)) * t1, E: E)
                alphaArc = min(acos(co), min(max(r.arcMax, 0), 40) * .pi / 180)
                return
            }
            orbiteSens = 1
        }
        var alpha = 0.0
        if !traverseeActive && r.arcMax > 0 && dist > 1.5 * arret {
            alpha = min(max(r.arcMax, 0), 40) * (0.5 + 0.5 * alea.suivant()) * .pi / 180
        }
        var h = cross(u, NORD)
        if length(h) < 1e-6 { h = cross(u, SIMD3<Double>(1, 0, 0)) }
        h = normalize(h)
        let beta = (2 * alea.suivant() - 1) * 25 * .pi / 180
        let signe: Double = alea.suivant() < 0.5 ? -1 : 1
        var n = normalize((signe * cos(beta)) * h + sin(beta) * cross(h, u))
        var E = cible
        for _ in 0..<4 {                                      // l'arrivée dépend de la tangente d'arrivée, et inversement
            let t1 = cos(alpha) * u - sin(alpha) * n
            E = cible - arret * t1
            let corde = E - S
            guard length(corde) > 1e-12 else { break }
            u = normalize(corde)
            n = normalize(n - dot(n, u) * u)
        }
        let L = length(E - S)
        let t0 = cos(alpha) * u + sin(alpha) * n
        arc = Arc(S: S, C: S + (0.5 * L / cos(alpha)) * t0, E: E)
        alphaArc = alpha
    }

    // 0.20 : tournage : l'arc passe à dSurvol de l'étoile frôlée (du côté de la ligne droite : le moins de virage
    // possible), et la vitesse y tombe à vF, comme à une arrivée, avant de repartir
    private func preparerArcSurvol(_ S: SIMD3<Double>, _ cible: SIMD3<Double>, _ arret: Double) {
        let X = dest[survol].centre
        var E = cible - arret * normalize(cible - S)
        var C = 0.5 * (S + E), t = 0.5
        var ecart = dSurvol                                   // écart du point de passage, corrigé ensuite
        for passe in 0..<3 {
            for _ in 0..<6 {
                let corde = E - S, L = length(corde)
                guard L > 1e-12 else { break }
                let uc = corde / L
                t = min(max(dot(X - S, uc) / L, 0.15), 0.85)  // où l'on passe près d'elle, le long de la corde
                var m = S + (t * L) * uc - X
                m -= dot(m, uc) * uc
                if length(m) < 1e-9 * L {
                    m = cross(uc, NORD)
                    if length(m) < 1e-6 { m = cross(uc, SIMD3<Double>(1, 0, 0)) }
                }
                let Q = X + ecart * normalize(m)
                let k0: Double = (1 - t) * (1 - t), k2: Double = t * t, k1: Double = 2 * t * (1 - t)
                C = (Q - k0 * S - k2 * E) / k1                // l'arc passe par Q
                E = cible - arret * normalize(E - C)
            }
            arc = Arc(S: S, C: C, E: E)
            // l'arc ne coupe pas forcément à angle droit : le plus près peut être ailleurs qu'en Q ; on corrige l'écart
            let dm = arc.distanceMin(X)
            if passe == 2 || dm <= 0 || abs(dm - dSurvol) < 0.01 * dSurvol { break }
            ecart *= dSurvol / dm
        }
        sF = arc.longueur - arc.reste(1 - t)
        alphaArc = acos(min(max(dot(normalize(C - S), normalize(E - S)), -1), 1))
    }

    private func commencerVoyage() {
        let d = dest[suivante]
        if !arcPret { preparerArc() }
        arcPret = false
        let E = arc.E
        if !traverseeActive && d.type == "trou_noir" {       // vu presque par la tranche, depuis le point d'arrivée
            var o = E - d.centre
            if length(o) < 1e-12 { o = SIMD3(0.3, -0.5, 0.2) }
            o = normalize(o)
            var w = NORD - dot(NORD, o) * o
            if length(w) < 1e-3 { w = SIMD3(1, 0, 0) - o.x * o }
            normalesDisque[suivante] = normalize(0.1736 * o + 0.9848 * normalize(w))
        }
        if !traverseeActive && d.estSysteme { fixerPlanOrbite(suivante, depuis: E) }   // 0.15 : vu en arrivant
        longueur = arc.longueur
        s = 0
        let v0 = r.vitesseDepartAL * PC_PAR_AL
        v0a = v0; v0b = min(v0, 0.5 * d.vue)          // 0.9 : départ à 0,7 AL/s d'emblée ; arrivée douce près d'une étoile
        sansArret = false
        if traverseeActive {                          // près du Soleil on passe sans s'arrêter ; aux bords, demi-tour
            v0a = v0; v0b = v0
            sansArret = d.type != "extremite"
        }
        // 0.20 : roulis réglé sur la vitesse de virage la plus forte du voyage (profil de vitesse × courbure)
        omegaPic = 0
        if alphaArc > 0 {
            for k in 1..<200 {
                let sk = longueur * Double(k) / 200, reste = longueur - sk
                var v = min(profil(sk, v0a), profil(reste, v0b))
                if sF >= 0 { v = min(v, profil(abs(sk - sF), vF)) }
                let e = arc.etat(arc.w(reste: reste))
                let dr = cross(e.T, NORD)
                guard length(dr) > 1e-6 else { continue }
                omegaPic = max(omegaPic, abs(v * dot(e.K, normalize(dr))))
            }
        }
        roulisMax = min(min(max(r.inclinaison, 0), 3) * alphaArc, 15 * .pi / 180)
        phase = .voyage; t = 0
        cam.avant = arc.etat(1).T
        (cam.droite, cam.haut) = base(cam.avant, droiteBase)
        droiteBase = cam.droite
    }

    // Profil de vitesse (voir l'en-tête) : selon la distance d au point le plus proche où l'on va lentement
    private func profil(_ d: Double, _ v0: Double) -> Double {
        let k = r.acceleration, vmax = r.vitesseMaxAL * PC_PAR_AL
        let proche = min(max((log10(0.1 * PC_PAR_AL) - log10(max(d, 1e-15))) / 3, 0), 1)   // 0 à 1
        let L = v0 + k * (1 + 2 * proche) * d
        return L / (1 + L / vmax)
    }

    // Virage : le regard pivote vers le départ de l'arc du voyage qui suit, autour d'un axe fixe.
    // Demi-tour (cible juste derrière) : on pivote autour de la verticale de l'écran, comme on tourne la tête.
    private func commencerVirage() {
        preparerArc()
        avant0 = cam.avant; avant1 = arc.etat(1).T
        let axe = cross(avant0, avant1)
        axeVirage = length(axe) < 1e-4 ? cam.haut : normalize(axe)
        phase = .virage; t = 0
    }

    // ---------------------------------------------------------------- traversée (touche V)
    // Renvoie vrai si la traversée commence, faux si elle s'arrête (ou si les bords manquent dans destinations.txt).
    func basculerTraversee() -> Bool {
        if traverseeActive { traverseeActive = false; sansArret = false; return false }   // fin du tronçon en douceur
        let bords = dest.indices.filter { dest[$0].type == "extremite" }
        guard bords.count >= 2,
              let soleil = dest.indices.first(where: { dest[$0].distanceAL == 0 && dest[$0].type == "etoile" }) else { return false }
        let a = bords[0], b = bords[1]
        etapesT = [a, soleil, b, soleil]
        let axe = normalize(dest[b].centre - dest[a].centre)
        var cote = cross(axe, NORD)
        if length(cote) < 1e-6 { cote = cross(axe, SIMD3(1, 0, 0)) }
        pointSoleil = dest[soleil].centre + normalize(cote) * 0.5 * PC_PAR_AL
        traverseeActive = true
        cam.pos = dest[a].centre; saut = true; vitesse = 0        // départ du bord A, regard vers le Soleil
        ici = a; etapeT = 1; suivante = etapesT[1]; arcPret = false
        commencerVoyage()
        return true
    }

    private func etapeSuivante() {
        ici = suivante
        etapeT = (etapeT + 1) % etapesT.count
        suivante = etapesT[etapeT]
        if dest[ici].type == "extremite" {           // au bord : demi-tour, puis retour vers le Soleil
            commencerVirage()
        } else {                                      // près du Soleil : on continue tout droit, vers l'autre bord
            commencerVoyage()
        }
    }

    func camera() -> Camera { cam }

    // ---------------------------------------------------------------- 0.20 : tournage (Tournage.swift)
    // Parcours imposés, sans hasard (graine fixe : le même parcours donne la même vidéo, en horizontal comme en
    // vertical). Chacun finit par une contemplation de la durée demandée ; « fini » passe alors à vrai.
    private func preparerTournage(_ graine: UInt64) {
        scenario = true; fini = false; traverseeActive = false; sansArret = false; enSaut = false
        survol = -1; sF = -1; orbiteVitesse = nil; orbiteSens = 1; dureeArrivee = nil; arcPret = false
        alea = Alea(graine: graine)
    }

    private func placerRegard(_ u: SIMD3<Double>) {
        cam.avant = u
        (cam.droite, cam.haut) = base(u, droiteBase)
        droiteBase = cam.droite
    }

    // Arrivée : départ à longueurAL (le long de l'arc) avant le point d'arrivée, du côté du Soleil (le Soleil lui-même :
    // depuis l'anticentre, le centre galactique derrière lui) ; puis « puis » secondes de contemplation
    func tournerArrivee(_ i: Int, longueurAL: Double, puis: Double, graine: UInt64) {
        preparerTournage(graine)
        let d = dest[i]
        var u = d.centre
        if length(u) < 1e-9 { u = SIMD3<Double>(1, 0, 0) }
        u = normalize(u)
        cam.pos = d.centre - (d.vue + longueurAL * PC_PAR_AL) * u
        placerRegard(u)
        saut = true; vitesse = 0
        ici = i; suivante = i; dureeArrivee = puis
        plansOrbite[i] = nil
        commencerVoyage()
    }

    // Orbite autour de la destination, à sa distance de vue, à vitesse constante (°/s) ; le milieu du rush est la vue
    // depuis le Soleil (pour une nébuleuse : la photo restituée, la forme la plus sûre)
    func tournerOrbite(_ i: Int, duree: Double, vitesse ov: Double, graine: UInt64) {
        preparerTournage(graine)
        let d = dest[i]
        var o = -d.centre
        if length(o) < 1e-9 { o = SIMD3<Double>(-1, 0, 0) }
        cam.pos = d.centre + d.vue * normalize(o)
        saut = true; vitesse = 0
        commencerContemplation(i, duree: duree)
        orbiteVitesse = ov
        orbiteAngle = -0.5 * ov * duree * .pi / 180
        cam.pos = d.centre + simd_quatd(angle: orbiteAngle, axis: orbiteAxe).act(orbiteDepart)
        viser(d.centre)
    }

    // Voyage de a à b, depuis la distance de vue de a (du côté de b), en frôlant éventuellement l'étoile f à
    // « distance » (pc) : la vitesse y tombe à « vitesse » (pc/s), comme à une arrivée ; puis « puis » secondes de
    // contemplation. Renvoie la plus petite distance réelle à l'étoile frôlée (pc), pour le journal.
    @discardableResult
    func tournerVoyage(de a: Int, vers b: Int, frole f: Int?, distance: Double, vitesse vPassage: Double,
                       puis: Double, graine: UInt64) -> Double? {
        preparerTournage(graine)
        let da = dest[a], db = dest[b]
        var u = db.centre - da.centre
        if length(u) < 1e-9 { u = SIMD3<Double>(1, 0, 0) }
        u = normalize(u)
        cam.pos = da.centre + da.vue * u
        placerRegard(u)
        saut = true; vitesse = 0
        ici = a; suivante = b; dureeArrivee = puis
        plansOrbite[b] = nil
        if let f = f { survol = f; dSurvol = distance; vF = max(vPassage, 1e-6) }
        commencerVoyage()
        return f.map { arc.distanceMin(dest[$0].centre) }
    }

    // ---------------------------------------------------------------- annonces
    var opaciteTexte: Double { min(t / 1.0, 1.0) }

    // 0.10 : dans la langue choisie (Langue.t : la clé est le texte français, traductions dans langues.txt)
    // 0.20 (demande d'Alex) : complet = app d'essai ; l'économiseur n'affiche que le nom de l'objet contemplé, ou
    // celui de la destination et la distance qui reste (le plaisir des yeux d'abord)
    func lignes(complet: Bool = true) -> [String] {
        if !complet {
            switch phase {
            case .contemplation: return [Langue.t(dest[ici].nom)]
            case .virage:
                return [Langue.t(dest[suivante].nom),
                        Langue.t("Reste : %1", Voyage.al(length(dest[suivante].centre - cam.pos) / PC_PAR_AL))]
            case .voyage:
                return [Langue.t(dest[suivante].nom), Langue.t("Reste : %1", Voyage.al((longueur - s) / PC_PAR_AL))]
            }
        }
        switch phase {
        case .contemplation:
            let d = dest[ici]
            var genre = Langue.t(d.libelle)
            genre = genre.prefix(1).uppercased() + genre.dropFirst()
            if d.type == "trou_noir" && d.masse > 0 && d.distanceAL > 0 {
                genre = Langue.t("%1 de %2 masses solaires à %3 du Soleil", genre, Voyage.nombre(d.masse), Voyage.al(d.distanceAL))
            } else if d.distanceAL > 0 {
                genre = Langue.t("%1 à %2 du Soleil", genre, Voyage.al(d.distanceAL))
            }
            var l = [Langue.t(d.nom), genre]
            if d.type == "etoile" && d.rayon > 1.5 { l.append(Langue.t("%1 fois le rayon du Soleil", Voyage.nombre(d.rayon))) }
            for k in d.composantes {                             // 0.15 : systèmes doubles et triples
                l.append(k.serree && k.periode > 0
                         ? Langue.t("Compagnon : %1, un tour en %2 (accéléré ici)", Langue.t(k.nom), Voyage.duree(k.periode))
                         : Langue.t("Compagnon : %1, à %2", Langue.t(k.nom), Voyage.al(k.a / 63241.077)))
            }
            if d.type == "trou_noir" {
                l.append(d.periode > 0 ? Langue.t("Compagnon : %1, un tour en %2", Langue.t(d.compagnon), Voyage.duree(d.periode))
                                       : Langue.t("Compagnon : %1", Langue.t(d.compagnon)))
                l.append(styleTrouNoir(d.masse, r.trousNoirsStyle) != 3
                         ? Langue.t("Révélé par Gaia au mouvement de son compagnon ; taille agrandie, disque imaginé")
                         : Langue.t("Révélé par Gaia au mouvement de son compagnon ; taille agrandie"))
            }
            return l
        case .virage:
            let d = dest[suivante]
            let reste = length(d.centre - cam.pos) / PC_PAR_AL
            return [Langue.t("Prochaine destination : %1", Langue.t(d.nom)), Langue.t("Distance : %1", Voyage.al(reste))]
        case .voyage:
            let vAL = vitesse / PC_PAR_AL                       // 1 AL/s = 31 557 600 fois la vitesse de la lumière
            let reste = (longueur - s) / PC_PAR_AL
            // tout près d'une étoile ou d'un trou noir (0.7) : la vitesse en km/s, sinon elle s'afficherait « 0 AL/s »
            let vitesseTexte = vAL >= 0.01 ? "\(Voyage.nombre(vAL)) \(Langue.t("AL"))/s  (\(Voyage.grand(vAL * 31_557_600)) c)"
                : (vAL * 31_557_600 >= 0.1 ? "\(Voyage.grand(vAL * 9.4607e12)) km/s  (\(Voyage.nombre(vAL * 31_557_600)) c)"
                                           : "\(Voyage.grand(vAL * 9.4607e12)) km/s")
            return [Langue.t(traverseeActive ? "Traversée : %1 → %2" : "Voyage : %1 → %2", Langue.t(dest[ici].nom), Langue.t(dest[suivante].nom)),
                    Langue.t("Vitesse : %1", vitesseTexte),
                    Langue.t("Reste : %1", Voyage.al(reste))]
        }
    }

    private static let fmt: NumberFormatter = {
        let f = NumberFormatter(); f.locale = Locale(identifier: "fr_FR"); f.numberStyle = .decimal; return f
    }()

    static func nombre(_ x: Double) -> String {
        fmt.locale = Langue.locale                          // 0.10 : 8 839,5 ; 8,839.5 ; 8.839,5…
        fmt.maximumFractionDigits = x < 10 ? 2 : (x < 100 ? 1 : 0)
        fmt.minimumFractionDigits = 0
        return fmt.string(from: NSNumber(value: x)) ?? "\(x)"
    }
    // Distances : en années-lumière, en unités astronomiques sous 0,01 AL, en kilomètres sous 0,01 UA
    static func al(_ x: Double) -> String {
        if x >= 0.01 || x == 0 { return nombre(x) + " " + Langue.t("AL") }
        let ua = x * 63241.077
        if ua >= 0.01 { return nombre(ua) + " " + Langue.t("UA") }
        return grand(ua * 149_597_870.7) + " km"
    }
    static func duree(_ jours: Double) -> String {          // 172,8 jours ; 3,6 ans
        jours < 730 ? Langue.t("%1 jours", nombre(jours.rounded()))
                    : Langue.t("%1 ans", nombre((jours / 365.25 * 10).rounded() / 10))
    }
    static func grand(_ x: Double) -> String {            // 5,7 milliards de ; 1,9 milliard de ; 12 000
        if x >= 1e9 {
            let v = (x / 1e8).rounded() / 10
            return Langue.t(v < 2 ? "%1 milliard de" : "%1 milliards de", nombre(v))
        }
        if x >= 1e6 {
            let v = (x / 1e5).rounded() / 10
            return Langue.t(v < 2 ? "%1 million de" : "%1 millions de", nombre(v))
        }
        return nombre(x.rounded())
    }
}
