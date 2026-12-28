// GaiaVoyage 0.8 — reconnaissance du processeur graphique et échelle de qualité.
//
// Chaque élément qui produit un rendu a ses réglages à chaque niveau (0 = machine très modeste, 9 = très puissante) :
// étoiles lues, lignes calculées, complément d'étoiles faibles, nébuleuses (lignes et pas), voile H-alpha, effets
// d'objectif, lentille des trous noirs, détail des étoiles vues de près. Le niveau 6 est celui de la 0.6 sur un M4
// à 10 cœurs graphiques (4 millions d'étoiles, 1 080 lignes, 30 images/s).
//
// Niveau de départ : d'après la puissance estimée (M4 10 cœurs = 1), puis le filet de sécurité de Rendu.swift
// descend d'un niveau si le rythme ne suit pas, et essaie de remonter de temps en temps. Le dernier niveau qui a
// tenu est retenu pour le lancement suivant (préférences de l'app ou de l'économiseur).
//   puissance Apple = cœurs graphiques × facteur de génération / 15
//   facteurs (estimés, ±20 %) : M1 1,0  M2 1,2  M3 1,35  M4 1,5  M5 1,75  M6 1,95 (au-delà : +10 % par génération)
//   Mac Intel : d'après le nom du processeur graphique (Intel HD 4000 ≈ 0,08 ... Radeon Pro 5500M ≈ 0,9)
import Foundation
import Metal
import IOKit

struct Niveau {
    let n: Int
    let etoiles: Double        // étoiles du catalogue lues au plus par image
    let lignes: Int            // lignes calculées au plus (l'image est agrandie jusqu'à l'écran)
    let complement: Double     // étoiles faibles procédurales autour de la caméra (0 = aucune, 1 = toutes)
    let nebLignes: Int         // lignes de l'image des nébuleuses (0 = pas de nébuleuses)
    let nebPas: Double         // pas le long de chaque rayon, au plus
    let halpha: Bool           // voile H-alpha
    let effets: Bool           // aigrettes, reflets et reflet d'objectif
    let lentillePas: Int       // trous noirs : pas de calcul au plus près du trou (0 = déviation simple seulement)
    let detailEtoile: Int      // étoile vue de près : 0 surface simple ... 3 tout (taches, protubérances, éjections)

    // r24 (ordre fixé par Alex le 19 déc.) : d'abord la définition de l'écran ; si 30 images/s ne tiennent pas, moins
    // d'étoiles (niveaux 9 à 4) ; à 0,1 million d'étoiles, 20 images/s sont admises (niveau 3) ; ensuite seulement
    // moins de lignes (niveaux 2 à 0). Même table que PC/commun.c.
    static let niveau20 = 3
    // r26 (Mac mini 2012, HD 4000, journal du 20 déc. : 13 à 19 images/s en 540 lignes, 68 000 taches pour 0,1 M
    // d'étoiles lues ; demandes d'Alex) : sur les machines faibles, les nuages des nébuleuses d'abord (niveau 0 :
    // 180 lignes, 24 pas : 200 fois moins de calcul qu'au niveau 9) ; ce sont les taches qui coûtent : leur nombre
    // est plafonné aux niveaux 0 à 3 (les étoiles en trop restent des points de 3 x 3), et aux niveaux 0 et 1 seules
    // les étoiles brillantes à l'œil (magnitude apparente < 3) gardent un halo.
    var taches: Int { n <= 3 ? [6000, 8000, 12000, 20000][n] : Int.max }
    var halosBrillantes: Bool { n <= 1 }
    static let table: [Niveau] = [
        Niveau(n: 0, etoiles: 1.0e5, lignes: 540,  complement: 0,   nebLignes: 180, nebPas: 24,  halpha: false, effets: false, lentillePas: 0,   detailEtoile: 0),
        Niveau(n: 1, etoiles: 1.0e5, lignes: 720,  complement: 0,   nebLignes: 270, nebPas: 48,  halpha: false, effets: true,  lentillePas: 0,   detailEtoile: 1),
        Niveau(n: 2, etoiles: 1.0e5, lignes: 900,  complement: 0,   nebLignes: 360, nebPas: 64,  halpha: true,  effets: true,  lentillePas: 150, detailEtoile: 1),
        Niveau(n: 3, etoiles: 1.0e5, lignes: 1080, complement: 0.5, nebLignes: 450, nebPas: 96,  halpha: true,  effets: true,  lentillePas: 250, detailEtoile: 2),
        Niveau(n: 4, etoiles: 2.0e5, lignes: 1080, complement: 0.5, nebLignes: 450, nebPas: 96,  halpha: true,  effets: true,  lentillePas: 250, detailEtoile: 2),
        Niveau(n: 5, etoiles: 4.0e5, lignes: 1080, complement: 1,   nebLignes: 540, nebPas: 128, halpha: true,  effets: true,  lentillePas: 400, detailEtoile: 2),
        Niveau(n: 6, etoiles: 1.0e6, lignes: 1080, complement: 1,   nebLignes: 540, nebPas: 128, halpha: true,  effets: true,  lentillePas: 600, detailEtoile: 3),
        Niveau(n: 7, etoiles: 2.5e6, lignes: 1080, complement: 1,   nebLignes: 540, nebPas: 128, halpha: true,  effets: true,  lentillePas: 600, detailEtoile: 3),
        Niveau(n: 8, etoiles: 6.0e6, lignes: 1080, complement: 1,   nebLignes: 720, nebPas: 160, halpha: true,  effets: true,  lentillePas: 600, detailEtoile: 3),
        Niveau(n: 9, etoiles: 1.6e7, lignes: 1080, complement: 1,   nebLignes: 900, nebPas: 192, halpha: true,  effets: true,  lentillePas: 600, detailEtoile: 3)]
}

struct Materiel {
    let nom: String
    let coeurs: Int
    let generation: Int          // 1 = M1 … ; 0 = pas une puce Apple M
    let puissance: Double        // 1 = M4 à 10 cœurs graphiques

    // niveau de départ : 6 pour une puissance de 1 ; un niveau de plus ou de moins par facteur 1,6 environ
    // r26 : machine faible (puissance < 0,15 : HD 4000...) : on part de 540 lignes, le filet de sécurité remonte
    var niveauDepart: Int { puissance < 0.15 ? 0 : min(max(Int((8 + 1.5 * log2(max(puissance, 0.01))).rounded()), 0), 9) }

    static func detecter(_ d: MTLDevice) -> Materiel {
        let nom = d.name
        var gen = 0
        if nom.hasPrefix("Apple"), let r = nom.range(of: "M[0-9]+", options: .regularExpression) {
            gen = Int(nom[r].dropFirst()) ?? 0
        }
        if gen == 0 {
            return Materiel(nom: nom, coeurs: 0, generation: 0, puissance: Materiel.puissanceAutre(nom))
        }
        let variante = nom.contains("Ultra") ? 3 : nom.contains("Max") ? 2 : nom.contains("Pro") ? 1 : 0
        var coeurs = coeursRegistre()
        if coeurs <= 0 {
            // versions les plus modestes (base, Pro, Max, Ultra) ; génération inconnue : celles du M6
            let t: [[Int]] = [[7, 14, 24, 48], [8, 16, 30, 60], [8, 14, 30, 60], [8, 16, 32, 64],
                              [10, 16, 32, 64], [12, 16, 32, 64]]
            coeurs = t[min(gen, 6) - 1][variante]
        }
        let facteurs = [1.0, 1.2, 1.35, 1.5, 1.75, 1.95]
        let f = gen <= 6 ? facteurs[gen - 1] : 1.95 * pow(1.1, Double(gen - 6))
        return Materiel(nom: nom, coeurs: coeurs, generation: gen, puissance: Double(coeurs) * f / 15)
    }

    // Mac Intel : processeurs graphiques connus (puissance relative au M4 10 cœurs ; estimations à ±30 %)
    private static func puissanceAutre(_ nom: String) -> Double {
        let n = nom.lowercased()
        let table: [(String, Double)] = [
            ("hd graphics 3000", 0.04), ("hd graphics 4000", 0.08), ("hd graphics 5000", 0.10),
            ("hd graphics 6000", 0.11), ("hd graphics 515", 0.06), ("hd graphics 615", 0.08), ("hd graphics 6", 0.09),
            ("iris pro", 0.16), ("iris plus", 0.13), ("iris", 0.12), ("uhd graphics 6", 0.10),
            ("geforce 9400", 0.03), ("geforce 320m", 0.04), ("geforce gt 6", 0.18), ("geforce gt 7", 0.22),
            ("radeon hd 6", 0.10), ("radeon r9 m", 0.40), ("radeon pro 4", 0.35), ("radeon pro 5", 0.45),
            ("firepro d300", 0.40), ("firepro d500", 0.45), ("firepro d700", 0.70),            // r39 : Mac Pro 2013, comme PC/commun.c
            ("radeon pro 555", 0.30), ("radeon pro 560", 0.45), ("radeon pro 570", 0.85), ("radeon pro 575", 1.00),
            ("radeon pro 580", 1.25), ("radeon pro 5300", 0.75), ("radeon pro 5500", 0.90), ("radeon pro 5600", 1.20),
            ("radeon pro 5700", 1.60), ("vega 16", 0.75), ("vega 20", 0.90), ("vega 48", 1.80), ("vega 56", 2.10),
            ("vega 64", 2.40), ("vega ii", 2.80), ("w5500x", 1.10), ("w5700x", 1.90), ("w6600x", 2.10),
            ("w6800x", 3.50), ("w6900x", 4.50), ("6800 xt", 4.00), ("6900 xt", 4.50), ("5700 xt", 2.00)]
        var meilleur: (Int, Double)? = nil                 // la correspondance la plus longue gagne
        for (cle, p) in table where n.contains(cle) {
            if meilleur == nil || cle.count > meilleur!.0 { meilleur = (cle.count, p) }
        }
        if let m = meilleur { return m.1 }
        if n.contains("intel") { return 0.08 }
        if n.contains("radeon") || n.contains("amd") { return 0.5 }
        if n.contains("nvidia") || n.contains("geforce") { return 0.2 }
        return 0.3
    }

    // Nombre de cœurs graphiques, tel que macOS le publie (0 si introuvable, par exemple dans un bac à sable strict)
    private static func coeursRegistre() -> Int {
        // 0.14 : port 0 (MACH_PORT_NULL) = le port principal par défaut, sur tous les systèmes ; kIOMainPortDefault
        // n'existe qu'à partir de macOS 12 et bloquait la construction pour Catalina (10.15)
        let s = IOServiceGetMatchingService(0, IOServiceMatching("AGXAccelerator"))
        guard s != 0 else { return 0 }
        defer { IOObjectRelease(s) }
        guard let v = IORegistryEntryCreateCFProperty(s, "gpu-core-count" as CFString, kCFAllocatorDefault, 0)?
                .takeRetainedValue() else { return 0 }
        return (v as? NSNumber)?.intValue ?? 0
    }
}
