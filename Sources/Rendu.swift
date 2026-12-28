// GaiaVoyage — moteur de rendu Metal (commun à l'app de test et à l'économiseur d'écran).
//
// 0.6 : à chaque image, le processeur choisit les feuilles du catalogue (octree) à lire : celles qui touchent le
// champ, et dans chacune seulement les étoiles assez lumineuses pour compter, vues d'ici. Au plus etoiles_max
// étoiles lues (4 millions par défaut) : au-delà, la coupure des plus faibles monte, et la lumière des étoiles
// laissées de côté est rendue par une tache floue par feuille (sa « lueur ») : rien ne s'éteint. Les étoiles faibles
// ne sont plus dessinées une à une (des millions de points saturaient le GPU) : le tri ajoute leur lumière dans un
// tampon d'entiers.
import MetalKit
import QuartzCore
import simd

// Même disposition que dans GaiaVoyage.metal : uniquement des vecteurs de 4, aucun piège d'alignement.
private struct Uniformes {
    var pos, droite, haut, avant, posAv, droiteAv, hautAv, avantAv: SIMD4<Float>
    var p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12: SIMD4<Float>
    var n0, n1: SIMD4<UInt32>
    var p13: SIMD4<Float>      // 0.13 : aigrettes et halos de l'étoile visée (voir le shader)
    var p14, p15, p16: SIMD4<Float>   // 0.15 : compagnons (étoiles principales 1 et 2) : position et halos, cœurs, tailles
    var n2: SIMD4<UInt32>      // 0.15 : mots des compagnons
    var p17, p18: SIMD4<Float> // 0.16 : rayon du disque (px) des étoiles principales 0, 1, 2 ; apparition du disque
    var p19: SIMD4<Float>      // r23 : ce que le catalogue du jeu a gardé de Gaia DR4 (complément : voir le shader)
    var b0, b1, b2, b3: SIMD4<Float>   // r23 : les 4 bulles les plus proches de la caméra
}
// Étoile résolue (struct Disque du shader) : centre en rayons de l'étoile (repère caméra), couleur et éclat,
// cellules / temps / bord / irrégularité, carré à dessiner (px) et apparition, rotation
private struct DisqueU { var c, col, p, e, r, m, s: SIMD4<Float>     // 0.13 : s.x = saturation du halo
                         var o1 = SIMD4<Float>(), o2 = SIMD4<Float>() }   // 0.15 : les autres étoiles du système
// p0 : image, opacité du texte, W, H ; texte : x, y, largeur, hauteur ; p1 : gamma, focale, gain de la Voie lactée,
// niveau de détail ; caméra (droite.w : couleur de la Voie lactée ; haut.w : son gamma) ; pos : caméra / rayon de la
// sphère peinte, fondu
private struct UniformesFinal {
    var p0, texte, p1, droite, haut, avant, pos, ha, tn0, tn1, tn2, tn3, tn4, fl0, fl1, fl2, fl3, cg0, cg1, cg2: SIMD4<Float>
    var fl4, fl5, fl6, fl7: SIMD4<Float>       // 0.13 : aigrettes, rayons divins, couronne, traînée de l'étoile visée
    // 0.15 : reflets d'objectif des compagnons (étoiles principales 1 et 2 ; même sens que fl0 à fl7) ; surface du
    // compagnon d'un trou noir (struct Disque du shader, sans le carré ni les voisines)
    var fm0, fm1, fm2, fm3, fm4, fm5, fm6, fm7: SIMD4<Float>
    var fn0, fn1, fn2, fn3, fn4, fn5, fn6, fn7: SIMD4<Float>
    var cs0, cs1, cs2, cs3, cs4, cs5, cs6: SIMD4<Float>
    var hors = SIMD4<Float>()                  // 0.20 : tournage : décalage du pixel pour la lentille d'un trou noir
}
// Carte de la Voie lactée : brillance (étoiles de magnitude 0 par degré carré) = ECHELLE_VL × e^4, e lu dans
// voie_lactee.webp (voir Outils/preparer_voie_lactee.py ; 0.8-0.10 : PNG sans perte de 7,8 Mo ; 0.11 : WebP
// qualité 84 ; 0.12 : qualité 90, 0,6 Mo ; macOS le lit depuis la 11 ; sous Catalina, l'original PNG)
private let ECHELLE_VL = 0.4
// Étoiles trop faibles pour compter : lumière < K0 × seuil (celle de la 0.5), relevée si le budget l'exige
private let K0 = 2e-4

private func f4(_ v: SIMD3<Double>) -> SIMD4<Float> { SIMD4(Float(v.x), Float(v.y), Float(v.z), 0) }

final class Rendu: NSObject, MTKViewDelegate {
    let device: MTLDevice
    private let file: MTLCommandQueue
    private let pipeEtoiles, pipeGalaxies, pipeLueurs, pipeAigrettes, pipeReflets, pipeNebuleuse, pipeFinal: MTLRenderPipelineState
    private let pipeDisque: MTLRenderPipelineState      // étoile résolue (0.7)
    private let calcRaz, calcComplement, calcTri, calcBorner: MTLComputePipelineState
    private let calcChaud, calcChaudTotal: MTLComputePipelineState     // point chaud d'un disque (0.9)
    private let args, listeAigrettes, listeReflets, comp: MTLBuffer
    private var brillantes: MTLBuffer                   // 0.20 : agrandie pour le tournage (tout le catalogue)
    private let chaud: MTLBuffer                        // 64 parts + le point chaud lissé (0.9)
    private var dernierTrou = -1                        // trou noir de l'image précédente (point chaud à refaire)
    private var capaciteTaches: Int
    private let bib: MTLLibrary                         // 0.20 : pour les programmes du tournage, créés à la demande
    private let stats: [MTLBuffer]                      // copies des compteurs, lues par le processeur (3 images)
    private let selections: [MTLBuffer]                 // feuilles lues à chaque image (3 images en cours au plus)
    private let lueurs: [MTLBuffer]                     // lueurs des étoiles non lues, une par feuille (idem)
    private let enVol = DispatchSemaphore(value: 3)     // … d'où ce sémaphore : jamais 4 images à la fois
    private var hdr: MTLTexture?, neb: MTLTexture?      // lumière des étoiles ; nébuleuses (demi-résolution)
    private var acc: MTLBuffer?                         // lumière des étoiles faibles (entiers, 3 par pixel)
    private var idx: [Int32] = [], mLim0: [Float] = []  // feuilles dans le champ, magnitude limite sans coupure
    private var coupure: Float = 0                      // relèvement de la coupure (magnitudes), lissé
    private var partBrillante = 1.0                     // seuil des taches complètes (× seuil), ajusté au besoin
    private let textureVide, noir: MTLTexture
    private let voieLactee: MTLTexture?          // fond de ciel (facultatif)
    private let halpha: MTLTexture?              // voile H-alpha (facultatif, 0.7)
    // 0.9 : centre galactique (image du télescope Roman, détail fin seulement) et sa projection (facultatif)
    private let centre: (texture: MTLTexture, h1: SIMD3<Float>, h2: SIMD3<Float>, c: SIMD3<Float>, texel: Double)?
    private let couleurs: [SIMD3<Float>]         // table des couleurs des étoiles, côté processeur
    private let debut = CACurrentMediaTime()     // origine du temps des animations
    private let ciel: Ciel
    private let nebuleuses: Nebuleuses?
    private let gaz: Gaz?                              // r34 : le gaz des nébuleuses (nebules.bin) ; sinon, en volume comme avant
    private let pipeGaz: MTLRenderPipelineState
    var etatGaz: String { gaz.map { "\($0.nuages.count) nébuleuses en gaz" } ?? "nébuleuses en volume (nebules.bin absent ou illisible)" }
    let ressources: Ressources
    private(set) var voyage: Voyage
    private(set) var reglages: Reglages
    private let texte = Texte()
    private let apercu: Bool
    private var tPrec: CFTimeInterval = 0, tTexte: CFTimeInterval = 0, tReflets = 0.0
    private var image: UInt32 = 0
    private var camPrec: Camera?
    var enPause = false
    var texteVisible = true
    var bandeauVisible = false                    // bandeau du bas affiché par la vue : le texte remonte
    // Luminosité (flèches haut et bas) : 0 = réglage de base ; chaque cran : exposition × 1,25 et gamma × 0,97
    static let niveauMax = 15
    private(set) var niveau = 0
    private var message = "", finMessage: CFTimeInterval = 0
    var surAnnonces: (([String], Double) -> Void)?       // r26 : annonces dessinées hors de l'image (VueGaia)
    private var lignesAnnonces: [String] = []
    // mesures, affichées par l'app de test dans le titre de la fenêtre
    private(set) var imagesParSeconde = 0.0
    private var msEtoiles = 0.0, msNebuleuses = 0.0, msFinal = 0.0
    private var nPoints = 0, nTaches = 0, nLues = 0
    private var compteur = 0, tCompteur: CFTimeInterval = 0
    private let verrou = NSLock()
    // qualité (0.8) : échelle de niveaux (Materiel.swift) ; départ selon la puce ou le dernier niveau qui a tenu,
    // puis filet de sécurité (un niveau de moins si le rythme baisse ; un essai d'un niveau de plus de temps en temps)
    let materiel: Materiel
    private(set) var niveauQualite = 6
    var qualite: Niveau { Niveau.table[niveauQualite] }
    // r40 : le filet de sécurité est le régulateur de Materiel.swift (niveau de -1 à 9 et plafond d'étoiles, d'après les images par
    // seconde) ; niveauQualite en est le reflet, 0 au moins
    private var regul = Regulateur(niveau: 6, plafond: 0, halos: 1)
    var niveauAffiche: Int { regul.niveau + 1 }   // le niveau montré : de 0 (15 images par seconde) à 10
    private(set) var lignesCalculees = 0          // pour le bandeau de l'app
    private let cleNiveau: String, clePlafond: String
    var changementDefinition: (() -> Void)?       // la vue recalcule la taille de son image
    let estApp = Bundle.main.bundleIdentifier?.hasSuffix(".essai") == true
    var etoilesCatalogue: Int { ciel.nEtoiles }
    let jeu: Jeu                                  // r23 : le jeu de données ouvert et ses règles
    // r23 : plafond d'images par seconde : celui du jeu (TEST : aucun, MINIMAL : 60, MEDIUM et ENORME : 30), sauf
    // si reglages.txt en donne un (images_par_seconde > 0)
    // r40 (Alex) : par classe de performance et selon l'écran, plus par jeu de données
    var cadence: Double {
        reglages.imagesParSeconde > 0 ? reglages.imagesParSeconde : Niveau.cadenceEcran(Niveau.cadenceClasse(regul.niveau), ecranHz)
    }
    // r39 : rythme de l'écran (images par seconde ; 0 : inconnu), donné par la vue. Sans lui, le filet de sécurité prenait un
    // écran à 24, 30 ou 50 images par seconde (4K en HDMI sur un Mac ancien) pour une puce trop lente, ou ne montait jamais.
    var ecranHz: Double = 0
    private var journal: FileHandle?, tJournal: CFTimeInterval = 0

    enum Erreur: Error, CustomStringConvertible {
        case donnees(String)
        var description: String { if case .donnees(let m) = self { return m }; return "" }   // r23 : le message seul
    }

    convenience init(vue: MTKView, ressources res: Ressources, apercu: Bool, jeu: Int? = nil) throws {
        try self.init(device: vue.device, format: vue.colorPixelFormat, ressources: res, apercu: apercu, jeu: jeu)
    }

    // 0.20 : sans vue (tournage des vidéos : aucune fenêtre n'affiche ce rendu)
    // r23 : jeu = rang du jeu de données demandé (Jeu.noms) ; nil : choix automatique selon le niveau de qualité
    init(device: MTLDevice?, format: MTLPixelFormat, ressources res: Ressources, apercu: Bool, jeu voulu: Int? = nil) throws {
        guard let dev = device, let q = dev.makeCommandQueue() else { throw Erreur.donnees("Metal indisponible") }
        self.device = dev; file = q; ressources = res; self.apercu = apercu
        let m = Materiel.detecter(dev)                        // (locale : self n'est pas encore prêt)
        materiel = m
        guard let uS = res.url("GaiaVoyage.metal") else { throw Erreur.donnees("GaiaVoyage.metal introuvable") }
        // r23 : jeu de données. Réglages et langue lus dès maintenant : le choix automatique suit le niveau de
        // qualité de départ, et les messages sont dans la langue de l'utilisateur.
        let regJ = Reglages.lire(res.url("reglages.txt"))
        Langue.charger(res.url("langues.txt"))
        Langue.choisir(regJ.langue)
        let apprisJ = UserDefaults.standard.object(forKey: "GaiaVoyage.niveau24." + m.nom) as? Int
        let nivJ = regJ.qualite >= 1 ? Int(regJ.qualite.rounded()) - 1 : (apprisJ ?? m.niveauDepart)
        guard let j = Jeu.pour(res, voulu: voulu, niveau: min(max(nivJ, 0), 9)) else {
            throw Erreur.donnees(Jeu.explication(Jeu.chercher(res)))
        }
        jeu = j
        guard let dC = j.donnees("ciel", format: "ciel-5"), let c = Ciel(donnees: dC, device: dev) else {
            throw Erreur.donnees(j.nom + ".dataset : " + Jeu.raison(.abime))
        }
        ciel = c
        NSLog("GaiaVoyage : jeu %@ (révision %ld, %.0f Mo), %ld étoiles", j.nom, j.revision, j.mo, c.nEtoiles)
        // les nébuleuses sont facultatives : sans elles, pas de nébuleuses en volume
        let nebs = j.donnees("nebuleuses", format: "neb-3").flatMap { Nebuleuses(donnees: $0, device: dev, file: q) }
        nebuleuses = nebs
        gaz = res.url("nebules.bin").flatMap { try? Data(contentsOf: $0) }.flatMap { Gaz(donnees: $0, device: dev, file: q) }
        // Shaders compilés ici : en cas d'erreur, le message de Metal remonte tel quel (à copier-coller).
        // 0.12 : sans fonctions de groupe SIMD (processeurs graphiques de la famille Mac 1 : Intel HD 4000 de 2012,
        // sous Catalina), le tri compte les étoiles une par une (SANS_SIMD)
        let options = MTLCompileOptions()
        options.preprocessorMacros = ["SANS_SIMD": NSNumber(value: dev.supportsFamily(.mac2) ? 0 : 1)]
        let bib = try dev.makeLibrary(source: String(contentsOf: uS, encoding: .utf8), options: options)
        self.bib = bib

        func pipeline(_ vs: String, _ fs: String, _ format: MTLPixelFormat, additif: Bool,
                      devant: Bool = false) throws -> MTLRenderPipelineState {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = bib.makeFunction(name: vs)
            d.fragmentFunction = bib.makeFunction(name: fs)
            d.colorAttachments[0].pixelFormat = format
            if additif {                                   // la lumière s'additionne, tout simplement
                let a = d.colorAttachments[0]!
                a.isBlendingEnabled = true
                a.rgbBlendOperation = .add; a.alphaBlendOperation = .add
                a.sourceRGBBlendFactor = .one; a.destinationRGBBlendFactor = .one
                a.sourceAlphaBlendFactor = .one; a.destinationAlphaBlendFactor = .one
                if devant {                                // 0.16 : globe d'étoile : sa lumière + (1 - opacité) × le fond
                    a.destinationRGBBlendFactor = .oneMinusSourceAlpha
                    a.destinationAlphaBlendFactor = .oneMinusSourceAlpha
                }
            }
            return try dev.makeRenderPipelineState(descriptor: d)
        }
        func calcul(_ nom: String) throws -> MTLComputePipelineState {
            guard let fn = bib.makeFunction(name: nom) else { throw Erreur.donnees("fonction \(nom) absente") }
            return try dev.makeComputePipelineState(function: fn)
        }
        pipeEtoiles = try pipeline("vsEtoile", "fsTache", .rgba16Float, additif: true)
        pipeGalaxies = try pipeline("vsGalaxie", "fsTache", .rgba16Float, additif: true)
        pipeLueurs = try pipeline("vsLueur", "fsTache", .rgba16Float, additif: true)
        pipeDisque = try pipeline("vsDisque", "fsDisque", .rgba16Float, additif: true, devant: true)
        pipeAigrettes = try pipeline("vsAigrette", "fsTache", .rgba16Float, additif: true)
        pipeReflets = try pipeline("vsReflet", "fsReflet", .rgba16Float, additif: true)
        pipeGaz = try pipeline("vsGaz", "fsGaz", .rgba16Float, additif: true, devant: true)
        pipeNebuleuse = try pipeline("vsEcran", "fsNebuleuse", .rgba16Float, additif: true)
        pipeFinal = try pipeline("vsEcran", "fsFinal", format, additif: false)
        calcRaz = try calcul("raz")
        calcComplement = try calcul("complement")
        calcTri = try calcul("trier")
        calcBorner = try calcul("borner")
        calcChaud = try calcul("point_chaud")
        calcChaudTotal = try calcul("point_chaud_total")

        let reg = Reglages.lire(res.url("reglages.txt"))     // variables locales : self n'est pas encore prêt
        Langue.charger(res.url("langues.txt"))                // 0.10 : textes en cinq langues
        Langue.choisir(reg.langue)
        let cle = "GaiaVoyage.niveau40." + m.nom               // r40 : noté comme à l'écran (0 à 10) ; les niveaux d'avant ne sont plus lus
        cleNiveau = cle
        clePlafond = "GaiaVoyage.plafond40." + m.nom
        let appris = UserDefaults.standard.object(forKey: cle) as? Int
        let nDepart = reg.qualite >= 1 ? Int(reg.qualite.rounded()) - 1 : (appris.map { $0 - 1 } ?? m.niveauDepart)
        let rg = Regulateur(niveau: nDepart, plafond: reg.qualite >= 1 ? 1e30
                            : (appris != nil ? UserDefaults.standard.double(forKey: "GaiaVoyage.plafond40." + m.nom) : 0),
                            halos: reg.qualite >= 1 ? 0 : (appris != nil ? UserDefaults.standard.double(forKey: "GaiaVoyage.halos40." + m.nom) : 1))
        regul = rg                                            // (par une variable locale : self n'est pas encore prêt, on ne le lit pas)
        niveauQualite = max(rg.niveau, 0)
        NSLog("GaiaVoyage : %@, %ld cœurs graphiques, puissance estimée %.2f, niveau de départ %ld", m.nom, m.coeurs,
              m.puissance, nDepart)
        // Tampons propres au GPU : compteurs des dessins indirects, listes d'étoiles (déjà décodées, 16 octets),
        // étoiles du complément. Taille fixe : 2 millions de taches = 32 Mo (0.5 : 254 Mo pour les seuls points).
        let ct = Int(min(max(reg.tachesMax.isFinite ? reg.tachesMax : 4e5, 1e4), 4e6))
        guard let a = dev.makeBuffer(length: 80, options: .storageModePrivate),
              let b = dev.makeBuffer(length: ct * 16, options: .storageModePrivate),
              let la = dev.makeBuffer(length: 4096 * 16, options: .storageModePrivate),
              let lr = dev.makeBuffer(length: 65 * 16, options: .storageModePrivate),      // r36 : 64 reflets, puis leur seuil
              let lc = dev.makeBuffer(length: Ciel.maxComplement * 16, options: .storageModePrivate) else {
            throw Erreur.donnees("mémoire GPU insuffisante")
        }
        args = a; brillantes = b; listeAigrettes = la; listeReflets = lr; comp = lc; capaciteTaches = ct
        guard let pc = dev.makeBuffer(length: 65 * 16, options: .storageModeShared) else {
            throw Erreur.donnees("mémoire GPU insuffisante")
        }
        memset(pc.contents(), 0, 65 * 16)
        chaud = pc
        let st = (0..<3).compactMap { _ in dev.makeBuffer(length: 80, options: .storageModeShared) }
        let se = (0..<3).compactMap { _ in dev.makeBuffer(length: max(c.nFeuilles, 1) * 8, options: .storageModeShared) }
        let lu = (0..<3).compactMap { _ in dev.makeBuffer(length: max(c.nFeuilles, 1) * 32, options: .storageModeShared) }
        guard st.count == 3, se.count == 3, lu.count == 3 else { throw Erreur.donnees("mémoire GPU insuffisante") }
        stats = st; selections = se; lueurs = lu

        // textures noires de 1 pixel : « pas de texte », « pas de nébuleuse »
        let dv = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: 1, height: 1, mipmapped: false)
        let dn = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba16Float, width: 1, height: 1, mipmapped: false)
        guard let tv = dev.makeTexture(descriptor: dv), let tn = dev.makeTexture(descriptor: dn) else {
            throw Erreur.donnees("texture")
        }
        let zeros = [UInt8](repeating: 0, count: 8)
        zeros.withUnsafeBytes {
            tv.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 1)
            tn.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: 8)
        }
        textureVide = tv; noir = tn
        // la carte de la Voie lactée est facultative : sans elle, ciel noir entre les étoiles (comme en 0.4)
        // 0.11 : WebP ; 0.12 : si le WebP n'est pas lisible (macOS 10.15 ne le lit pas), l'original PNG
        voieLactee = j.donnees("voie_lactee", format: "webp").flatMap { Rendu.chargerVoieLactee($0, device: dev, file: q) }
            ?? j.donnees("voie_lactee_png", format: "png").flatMap { Rendu.chargerVoieLactee($0, device: dev, file: q) }
        halpha = j.donnees("halpha", format: "png").flatMap { Rendu.chargerHalpha($0, device: dev, file: q) }
        centre = Rendu.chargerCentre(j, device: dev, file: q)
        let pl = c.lut.contents().bindMemory(to: Float.self, capacity: 1024)
        couleurs = (0..<256).map { SIMD3<Float>(pl[4 * $0], pl[4 * $0 + 1], pl[4 * $0 + 2]) }
        reglages = reg
        niveau = min(max(Int(reg.luminosite.rounded()), 0), Rendu.niveauMax)
        let v = Voyage(destinations: Rendu.surCatalogue(lireDestinations(res.url("destinations.txt"), champ: reg.champ,
                                                                         taille: reg.tailleEtoiles), c), reglages: reg)
        v.modelees = Set(nebs?.liste.map { $0.nom } ?? [])       // locale : self n'est pas encore prêt
        voyage = v
        super.init()
    }

    // Voile H-alpha (0.7) : intensité sur un octet (canal rouge du PNG), même projection que la Voie lactée
    // 0.9 : centre galactique : centre_galactique.jpg (gris, un octet) et centre_galactique.txt (projection),
    // préparés par Outils/preparer_centre_galactique.py ; même chargement que le voile H-alpha
    private static func chargerCentre(_ jeu: Jeu, device: MTLDevice, file: MTLCommandQueue)
        -> (texture: MTLTexture, h1: SIMD3<Float>, h2: SIMD3<Float>, c: SIMD3<Float>, texel: Double)? {
        guard let ui = jeu.donnees("centre_galactique", format: "jpeg"),
              let ut = jeu.donnees("centre_galactique_txt", format: "texte") else { return nil }
        let txt = String(decoding: ut, as: UTF8.self)
        var v: [String: [Double]] = [:]
        for ligne in txt.components(separatedBy: .newlines) where !ligne.hasPrefix("#") {
            let kv = ligne.split(separator: "=", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            if kv.count == 2 { v[kv[0]] = kv[1].split(separator: " ").compactMap { Double($0) } }
        }
        func f3(_ k: String) -> SIMD3<Float>? {
            guard let a = v[k], a.count == 3 else { return nil }
            return SIMD3<Float>(Float(a[0]), Float(a[1]), Float(a[2]))
        }
        guard let h1 = f3("h1"), let h2 = f3("h2"), let c = f3("c"), let texel = v["texel"]?.first, texel > 0,
              let t = chargerHalpha(ui, device: device, file: file) else { return nil }
        return (t, h1, h2, c, texel)
    }

    private static func chargerHalpha(_ d: Data, device: MTLDevice, file: MTLCommandQueue) -> MTLTexture? {
        guard let im = decoderImage(d) else { return nil }
        let w = im.largeur, h = im.hauteur
        var r = [UInt8](repeating: 0, count: w * h)
        for i in 0..<(w * h) { r[i] = im.pixels[4 * i] }
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: w, height: h, mipmapped: true)
        desc.usage = [.shaderRead, .renderTarget]
        guard let t = device.makeTexture(descriptor: desc), let cmd = file.makeCommandBuffer(),
              let blit = cmd.makeBlitCommandEncoder() else { return nil }
        r.withUnsafeBytes {
            t.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: w)
        }
        blit.generateMipmaps(for: t)
        blit.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
        return t
    }

    // Carte de la Voie lactée : image PNG sans perte (7,8 Mo au lieu de 32 ; WebP en 0.6-0.7), ligne du haut = pôle nord galactique.
    // Pixels lus tels quels, sans conversion de couleur ; versions réduites calculées par le GPU.
    private static func chargerVoieLactee(_ d: Data, device: MTLDevice, file: MTLCommandQueue) -> MTLTexture? {
        guard let im = decoderImage(d) else { return nil }
        let w = im.largeur, h = im.hauteur
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: w, height: h, mipmapped: true)
        desc.usage = [.shaderRead, .renderTarget]          // renderTarget : pour generateMipmaps, par prudence
        guard let t = device.makeTexture(descriptor: desc), let cmd = file.makeCommandBuffer(),
              let blit = cmd.makeBlitCommandEncoder() else { return nil }
        im.pixels.withUnsafeBytes {
            t.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: w * 4)
        }
        blit.generateMipmaps(for: t)
        blit.endEncoding(); cmd.commit(); cmd.waitUntilCompleted()
        return t
    }

    // Relit reglages.txt et destinations.txt sans redémarrer : touche R, ou (0.9) dès que l'un des deux fichiers est
    // enregistré (app de test : vérifié chaque seconde par la vue)
    private var datesFichiers: [Date?] = []
    private func dates() -> [Date?] {
        ["reglages.txt", "destinations.txt", "langues.txt"].map { n in
            ressources.url(n).flatMap { try? FileManager.default.attributesOfItem(atPath: $0.path)[.modificationDate] as? Date }
        }
    }
    func fichiersModifies() -> Bool {
        let d = dates()
        if datesFichiers.isEmpty { datesFichiers = d; return false }
        guard d != datesFichiers else { return false }
        datesFichiers = d
        relire()
        annoncer(Langue.t("Réglages relus"))
        return true
    }

    func relire() {
        datesFichiers = dates()
        reglages = Reglages.lire(ressources.url("reglages.txt"))
        Langue.charger(ressources.url("langues.txt"))
        Langue.choisir(reglages.langue)
        niveau = min(max(Int(reglages.luminosite.rounded()), 0), Rendu.niveauMax)
        voyage.r = reglages
        let d = Rendu.surCatalogue(lireDestinations(ressources.url("destinations.txt"), champ: reglages.champ,
                                                    taille: reglages.tailleEtoiles), ciel)
        if !d.isEmpty && d.count != voyage.dest.count {
            let m = voyage.modelees
            voyage = Voyage(destinations: d, reglages: reglages)
            voyage.modelees = m
        } else if !d.isEmpty {
            voyage.dest = d                           // 0.12 : mêmes destinations, distances de vue peut-être changées
        }
        if reglages.qualite >= 1 {                    // niveau fixe choisi dans reglages.txt
            regul = Regulateur(niveau: Int(reglages.qualite.rounded()) - 1, plafond: 1e30, halos: 0)
            niveauQualite = max(regul.niveau, 0)
            changementDefinition?()
        }
    }

    // 0.12 : chaque étoile de destinations.txt (rayon et magnitude connus) posée exactement sur son point du
    // catalogue, avec son mot : l'étoile visée et ce point ne font plus qu'un (voir Ciel.jumeau)
    static func surCatalogue(_ ds: [Destination], _ ciel: Ciel) -> [Destination] {
        ds.map { d in
            // 0.15 : système serré (Spica, Capella, Algol) : un seul point dans le catalogue, avec la lumière de tous
            let M = d.composantes.contains(where: { $0.serree }) ? d.mvEnsemble : d.mv
            guard d.type == "etoile", d.rayon > 0, d.mv < 50, d.distanceAL > 0,
                  let j = ciel.jumeau(de: d.centre, magnitude: M) else { return d }
            var e = d
            e.centre = j.p; e.motCatalogue = j.mot; e.mCatalogue = j.M
            return e
        }
    }

    func passer() { voyage.passer() }
    // Touches S, N, T (0.9) : étoile nommée, nébuleuse ou amas, trou noir suivant
    func suivant(_ famille: String) {
        if voyage.allerSuivant(famille) == nil { annoncer(Langue.t("Aucune destination de ce genre dans destinations.txt")) }
    }
    // Touche R (0.9) : réglages relus, puis nouveau parcours au hasard à partir d'ici
    func recommencer() {
        relire()
        voyage.recommencer()
    }
    @discardableResult
    func traversee() -> Bool {
        let avant = voyage.traverseeActive
        let actif = voyage.basculerTraversee()
        annoncer(Langue.t(actif ? "Traversée du catalogue, d'un bord à l'autre (V pour arrêter)"
                 : avant ? "Fin de la traversée" : "Traversée impossible : bords du catalogue absents de destinations.txt"))
        return actif
    }
    // Touche L (0.10) : langue suivante (anglais, français, espagnol, allemand, italien), notée dans reglages.txt
    func langueSuivante() {
        Langue.suivante()
        reglages.langue = Langue.code
        enregistrer("langue", Langue.code, "touche L : en, fr, es, de, it (ordre du site) ; auto = langue du Mac")
        annoncer(Langue.nom)
    }
    // Espace : pause (0.10 : annoncée)
    func basculerPause() {
        enPause.toggle()
        if enPause { annoncer(Langue.t("Pause")) }
    }

    // Flèches haut et bas : un cran de luminosité ; le niveau est noté dans reglages.txt (l'économiseur le prendra
    // à la prochaine installation)
    func luminosite(_ delta: Int) {
        let n = min(max(niveau + delta, 0), Rendu.niveauMax)
        annoncer(Langue.t("Luminosité : %1 / %2", "\(n)", "\(Rendu.niveauMax)") + (n == 6 ? " " + Langue.t("(par défaut)") : ""))
        guard n != niveau else { return }
        niveau = n
        reglages.luminosite = Double(n)
        enregistrer("luminosite", "\(n)", "flèches haut et bas de l'app d'essai (0 à 15 ; 6 par défaut depuis la 0.10)")
    }

    private func annoncer(_ m: String) { message = m; finMessage = CACurrentMediaTime() + 2.5; tTexte = 0 }

    // Inscrit un choix fait au clavier dans reglages.txt (luminosité, langue) : l'économiseur le prendra à la
    // prochaine installation
    private func enregistrer(_ cle: String, _ valeur: String, _ commentaire: String) {
        guard let d = ressources.dossier else { return }            // économiseur : rien à écrire
        let u = d.appendingPathComponent("reglages.txt")
        guard var t = try? String(contentsOf: u, encoding: .utf8) else { return }
        let gauche = cle.padding(toLength: 15, withPad: " ", startingAt: 0) + "= " + valeur
        let ligne = gauche.padding(toLength: max(gauche.count + 1, 29), withPad: " ", startingAt: 0) + "# " + commentaire
        if let r = t.range(of: "(?m)^" + cle + "[ \\t]*=.*$", options: .regularExpression) {
            t.replaceSubrange(r, with: ligne)
        } else {
            t += (t.hasSuffix("\n") ? "" : "\n") + ligne + "\n"
        }
        try? t.write(to: u, atomically: true, encoding: .utf8)
        datesFichiers = dates()                                     // notre propre écriture : rien à relire
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { hdr = nil; neb = nil; acc = nil }

    // Temps de calcul du GPU (moyenne glissante sur environ une demi-seconde) et compteurs de l'image
    private func mesurer(_ cmd: MTLCommandBuffer, _ quoi: Int, stats s: MTLBuffer? = nil) {
        cmd.addCompletedHandler { [weak self] c in
            guard let self = self else { return }
            let ms = max(c.gpuEndTime - c.gpuStartTime, 0) * 1000
            var p = 0, t = 0
            if let s = s {
                let a = s.contents().bindMemory(to: UInt32.self, capacity: 20)
                p = Int(a[16]); t = Int(a[5])
            }
            self.verrou.lock()
            switch quoi {
            case 0: self.msEtoiles += (ms - self.msEtoiles) * 0.06; self.nPoints = p; self.nTaches = t
            case 1: self.msNebuleuses += (ms - self.msNebuleuses) * 0.06
            default: self.msFinal += (ms - self.msFinal) * 0.06
            }
            self.verrou.unlock()
        }
    }

    // Pour le bandeau : temps GPU (étoiles, nébuleuses, final) en ms, étoiles faibles déposées, taches, étoiles lues
    func mesures() -> (Double, Double, Double, Int, Int, Int) {
        verrou.lock(); defer { verrou.unlock() }
        return (msEtoiles, msNebuleuses, msFinal, nPoints, nTaches, nLues)
    }

    // ---------- choix des feuilles du catalogue lues à cette image (processeur, avant le GPU)
    // Une feuille est lue si sa sphère englobante touche le champ (au début ou à la fin de la pose, marge des halos
    // comprise). On n'y lit que ses étoiles assez lumineuses pour compter vues du point de la feuille le plus proche
    // de la caméra : elles y sont rangées de la plus brillante à la plus faible, et ciel.tables dit combien il y en
    // a sous chaque magnitude. Si le total dépasse le budget, la coupure monte d'autant de magnitudes qu'il faut,
    // partout à la fois : on retire d'abord les étoiles les plus faibles (invisibles une à une), rien ne disparaît.
    // Les étoiles laissées de côté ne sont pas perdues : chaque feuille dessine leur lumière totale (tables de
    // ciel.bin) en une tache floue, centrée sur ses étoiles et aussi large qu'elles (« lueur » : liste lu).
    // Renvoie : feuilles retenues, étoiles lues, facteur de coupure (× seuil), lueurs à dessiner.
    private struct Vue { let focale, expo, seuilLin, var0, hauteur: Double }
    private func choisirFeuilles(_ cam: Camera, _ av: Camera, tanX: Double, tanY: Double, mBase: Double,
                                 gainDiffus: Double, budget: Int, vue: Vue,
                                 dans sel: MTLBuffer, lueurs lu: MTLBuffer) -> (Int, Int, Double, Int) {
        let nf = ciel.nFeuilles
        let nx = sqrt(1 + tanX * tanX), ny = sqrt(1 + tanY * tanY)
        func dansLeChamp(_ v: SIMD3<Double>, _ c: Camera, _ R: Double) -> Bool {    // même test que les nébuleuses
            let z = dot(v, c.avant)
            if z < -R { return false }
            let x = dot(v, c.droite), y = dot(v, c.haut)
            if (abs(x) - z * tanX) / nx > R { return false }
            return (abs(y) - z * tanY) / ny <= R
        }
        let bonusDiffus = Float(2.5 * log10(max(gainDiffus, 1e-6)))
        idx.removeAll(keepingCapacity: true); mLim0.removeAll(keepingCapacity: true)
        for i in 0..<nf {
            let c = ciel.centres[i], R = ciel.rayonsFeuilles[i]
            let v = c - cam.pos
            guard dansLeChamp(v, cam, R) || dansLeChamp(c - av.pos, av, R) else { continue }
            let h = R * 0.57735027                         // demi-côté du cube
            let e = SIMD3(max(abs(v.x) - h, 0), max(abs(v.y) - h, 0), max(abs(v.z) - h, 0))
            let d = max(length(e), 1e-3)                   // distance au point le plus proche (pc)
            var m = Float(mBase - 5 * log10(d / 10))
            if ciel.diffuses[i] { m += bonusDiffus }
            idx.append(Int32(i)); mLim0.append(m)
        }
        // étoiles de la feuille k de magnitude absolue <= m (tables : M < -10, -9, …, +21 ; interpolées entre deux)
        let t = ciel.tables, nb = ciel.nombres
        func compte(_ k: Int, _ m: Float) -> Int {
            let x = m + 10
            if !(x < 31) { return Int(nb[k]) }               // (aussi si x n'est pas un nombre : tout lire)
            if x <= 0 { return Int(t[32 * k]) }
            let j = Int(x), f = x - Float(j)
            let a = Float(t[32 * k + j]), b = Float(t[32 * k + j + 1])
            return min(Int((a + (b - a) * f).rounded(.up)), Int(nb[k]))
        }
        func total(_ s: Float) -> Int {
            var n = 0
            for q in 0..<idx.count { n += compte(Int(idx[q]), mLim0[q] - s) }
            return n
        }
        var s: Float = 0
        if total(0) > budget {                             // coupure à relever : recherche par dichotomie
            var bas: Float = 0, haut: Float = 4
            while total(haut) > budget && haut < 64 { bas = haut; haut *= 2 }
            for _ in 0..<12 { let m = 0.5 * (bas + haut); if total(m) > budget { bas = m } else { haut = m } }
            s = haut
        }
        // monte tout de suite si le budget l'exige ; redescend en douceur (pas de lueur qui « pompe »)
        s = max(s, coupure - 0.05)
        coupure = s
        let p = sel.contents().bindMemory(to: UInt32.self, capacity: 2 * max(nf, 1))
        let pl = lu.contents().bindMemory(to: Float.self, capacity: 8 * max(nf, 1))
        let L = ciel.lumieres, C = ciel.couleursLueur
        let seuilLueur = 0.001 * vue.seuilLin                  // pic sous lequel une lueur n'est pas dessinée
        var n = 0, debut = 0, nl = 0
        for q in 0..<idx.count {
            let k = Int(idx[q]), m = mLim0[q] - s, c = compte(k, m)
            if c > 0 { p[2 * n] = UInt32(k); p[2 * n + 1] = UInt32(debut); n += 1; debut += c }
            // lueur des étoiles non lues (rangées après les c premières) : lumière interpolée entre deux seuils
            let x = m + 10
            guard x < 31, c < Int(nb[k]) else { continue }
            var lum: Float, j: Int
            if x <= 0 { lum = L[32 * k]; j = 0 } else {
                j = Int(x); let f = x - Float(j)
                lum = L[32 * k + j] + (L[32 * k + j + 1] - L[32 * k + j]) * f
                if f > 0.5 { j += 1 }
            }
            guard lum > 0 else { continue }
            let g = ciel.centresEtoiles[k], sig = ciel.dispersions[k]
            let dv = g - cam.pos, z = dot(dv, cam.avant)
            guard z > 1e-3 else { continue }                    // derrière la caméra
            let sp = vue.focale * sig / z                       // dispersion à l'écran (px)
            let lumiere = Double(lum) * (ciel.diffuses[k] ? gainDiffus : 1)
            let pic = lumiere * 100 / max(dot(dv, dv), 1e-6) * vue.expo / (2 * Double.pi * (vue.var0 + sp * sp))
            guard pic > seuilLueur, sp < 0.25 * vue.hauteur else { continue }
            let o = 8 * nl
            pl[o] = Float(g.x); pl[o + 1] = Float(g.y); pl[o + 2] = Float(g.z); pl[o + 3] = Float(sig)
            pl[o + 4] = Float(lumiere); pl[o + 5] = Float(C[32 * k + min(j, 31)]); pl[o + 6] = 0; pl[o + 7] = 0
            nl += 1
        }
        return (n, debut, K0 * pow(10, 0.4 * Double(s)), nl)
    }

    // ---------- étoile visée et trou noir proche (0.7, revus en 0.8 et 0.12)
    // Étoile visée : la destination (étoile de rayon connu). 0.12 : posée sur son point du catalogue, elle prend son
    // relais dès que sa lumière approche du plafond (sinon à 0,5 AL) ; ce point est alors masqué. En approchant, son
    // éclat ne croît plus qu'à peine (0.8 : plus de « grosse tache blanche ») ; 0.12 : son disque remplace la tache
    // quand il atteint la taille apparente de la tache (même diamètre), surexposé d'abord, puis l'exposition
    // s'adapte ; les halos de la tache s'effacent jusqu'à 3 fois sa taille, le halo du disque prend le relais.
    // Trou noir : la destination de type trou_noir à moins de 100 000 rayons (agrandis) ; sinon tn0.w = 0.
    // 0.15 : jusqu'à 3 étoiles principales (l'étoile visée et ses compagnons) : chacune sa tache (p9, p14, p15 et
    // leurs mots), son disque, son reflet d'objectif (fl, fm, fn) ; compagnon d'un trou noir : fm et cs.
    private struct Cible {
        var p9 = SIMD4<Float>(), p10 = SIMD4<Float>(), p11 = SIMD4<Float>(0, 100, 0, 0)
        var motVise: UInt32 = 0
        var p14 = SIMD4<Float>(), p15 = SIMD4<Float>(), p16 = SIMD4<Float>(), n2 = SIMD4<UInt32>()
        var p17 = SIMD4<Float>(), p18 = SIMD4<Float>()                   // 0.16 : disques des étoiles principales
        var disques: [DisqueU] = []
        var tn = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 5)
        var fl = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 8)     // reflet d'objectif (passe finale) ; fl[3] : 0.9
                                                                         // 0.13 : fl[4...7], étoile visée
        var fm = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 8)     // 0.15 : compagnon 1 (ou d'un trou noir)
        var fn = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 8)     // 0.15 : compagnon 2
        var cs = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 7)     // 0.15 : surface du compagnon d'un trou noir
        var p13 = SIMD4<Float>(-1, 1, 0, 0)                              // 0.13 : -, -, taille (saturation), -
        var trou = -1                                                    // trou noir dessiné (indice), sinon -1
    }

    private func indiceCouleur(_ bv: Double) -> Int { Int(min(max(((bv + 0.4) / 2.4 * 255).rounded(), 0), 255)) }

    // couleur d'une surface d'étoile (lumière linéaire, luminance 1), saturée comme les étoiles, un peu plus ;
    // les étoiles froides vues de près tirent davantage vers le rouge (Bételgeuse, Antarès : choix artistique)
    private func couleurSurface(_ bv: Double) -> SIMD3<Float> {
        let i = indiceCouleur(bv)
        let c = couleurs[i], lum = SIMD3<Float>(0.2126, 0.7152, 0.0722)
        var x = min(max((Float(i) - 170) / 85, 0), 1)
        x = x * x * (3 - 2 * x)
        let s = Float(reglages.saturation) * (1 + Float(reglages.rougeur) * x) * 1.2
        let l = dot(c, lum)
        var d = simd_max(SIMD3<Float>(repeating: l) + s * (c - SIMD3<Float>(repeating: l)), SIMD3<Float>(repeating: 0))
        let r = Float(min(max(reglages.rougeur * 2, 0), 1)) * x            // 1 pour rougeur = 0,5
        d.y *= 1 - 0.55 * r; d.z *= 1 - 0.7 * r
        return d / max(dot(d, lum), 1e-6)
    }

    private func motEtoile(_ m: Double, _ bv: Double, _ rayon: Double) -> UInt32 {     // même codage que ciel.bin
        let qm = UInt32(min(max(((m + 20) * 1000).rounded(), 0), 65535))
        let qr = UInt32(min(max(((log2(max(rayon, 1e-3)) + 4) * 8).rounded(), 0), 127))
        return qm | (UInt32(indiceCouleur(bv)) << 16) | (qr << 24)
    }

    private func lisse01(_ x: Double) -> Double { let t = min(max(x, 0), 1); return t * t * (3 - 2 * t) }

    // Crépitement d'un néon usé : presque stable, petites variations 14 fois par seconde, coupures brèves, et de temps
    // en temps une courte rafale. Pour le reflet du point le plus chaud d'un disque (objets compacts).
    private func neon(_ t: Double, _ graine: Double, force: Double) -> Double {
        func h(_ x: Double) -> Double { let v = sin(x) * 43758.5453; return v - floor(v) }
        let k = floor(t * 14)
        let h1 = h(k * 12.9898 + graine * 78.233), h2 = h(k * 39.3468 + graine * 11.135)
        var v = 0.86 + 0.14 * h1
        if h2 < 0.07 { v *= 0.15 + 0.3 * h1 }
        let b = floor(t / 7)
        if h(b * 91.7 + graine) < 0.4 && (t / 7 - b) < 0.09 { v *= h1 < 0.5 ? 0.25 : 1.15 }
        return 1 + (v - 1) * force
    }

    // Trou noir le plus proche (destination ici ou suivante), à moins de 100 000 rayons
    private func trouNoirProche(_ cam: Camera) -> (i: Int, D: Double)? {
        let v = voyage
        var tn: (i: Int, D: Double)? = nil
        for i in [v.ici, v.suivante] where i >= 0 && i < v.dest.count && v.dest[i].type == "trou_noir" {
            let D = length(v.dest[i].centre - cam.pos) / rayonTrouNoir(v.dest[i].masse)
            if D < 1e5 && (tn == nil || D < tn!.D) { tn = (i, D) }
        }
        return tn
    }

    // Très légère vibration de la caméra près d'un trou noir actif : on est trop près (0,04° au plus)
    private func secouer(_ c: Camera, _ temps: Double) -> Camera {
        guard reglages.trousNoirs > 0, let t = trouNoirProche(c),
              styleTrouNoir(voyage.dest[t.i].masse, reglages.trousNoirsStyle) == 1 else { return c }
        let proche = lisse01((300 - t.D) / 200)                 // rien au-delà de 300 rayons, tout sous 100
        guard proche > 0 else { return c }
        let a = 0.0007 * proche                                 // radians
        let ax = a * (sin(temps * 23.1) * 0.6 + sin(temps * 37.7 + 1.3) * 0.4)
        let ay = a * (sin(temps * 29.3 + 0.7) * 0.6 + sin(temps * 41.9 + 2.1) * 0.4)
        var s = c
        s.avant = normalize(c.avant + ax * c.droite + ay * c.haut)
        s.droite = normalize(c.droite - dot(c.droite, s.avant) * s.avant)
        s.haut = cross(s.droite, s.avant)
        return s
    }

    // 0.12 : paramètres du dessin des taches pour cette image (mêmes valeurs que les uniformes p0 à p4), pour
    // calculer ici, comme le shader (evaluer), la lumière et la taille apparente de l'étoile visée
    struct Pinceau {
        var expo = 1.0, seuilLin = 0.001, var0 = 0.45, ech = 1.0
        var h1p = 0.04, h1v = 13.0, h2p = 0.006, h2v = 282.0
        var hl = 0.35, hlRef = 3.0, hlMax = 8.0, contraste = 1.06, tailleRef = 0.92, dMax = 5.0
    }

    // lumière reçue d'une étoile, comme evaluer (exposition, contraste), sans le plafond de l'étoile visée
    private func fluxTache(_ M: Double, _ dist: Double, _ p: Pinceau) -> Double {
        var f = pow(10, -0.4 * M) * 100 / max(dist * dist, 1e-24) * p.expo
        let fs = p.seuilLin * 2 * Double.pi * p.var0
        if f > fs { f *= pow(f / fs, p.contraste - 1) }
        return f
    }

    // rayon apparent de la tache de l'étoile visée (px, à 1080 lignes) : là où sa lumière (cœur et halos, comme le
    // shader, plafond compris) retombe au niveau 1, soit 63 % du blanc à l'écran ; 1,5 px au moins
    private func rayonTache(_ mot: UInt32, _ dist: Double, _ p: Pinceau) -> Double {
        let M = Double(mot & 0xFFFF) * 0.001 - 20
        var f = fluxTache(M, dist, p)
        if f > 400 { f = 400 * (1 + 0.25 * log(f / 400)) }
        f = min(f, 3e4)
        let R = exp2(Double((mot >> 24) & 0x7F) * 0.125 - 4)
        let D = min(p.dMax, p.tailleRef * pow(R, 1.0 / 3) / max(dist, 1e-6))
        let v0 = p.var0 + D * D * 0.0625
        let g = min(max(exp2(1.3287712 * (p.hlRef - M) * p.hl), 1), p.hlMax), l = g.squareRoot()
        let va = p.h1v * l, vb = p.h2v * l
        let w0 = f * max(1 - p.h1p - p.h2p, 0), w1 = f * p.h1p * g, w2 = f * p.h2p * g
        func I(_ r: Double) -> Double {
            w0 / (2 * Double.pi * v0) * exp(-r * r / (2 * v0)) + w1 / (2 * Double.pi * va) * exp(-r * r / (2 * va))
                + w2 / (2 * Double.pi * vb) * exp(-r * r / (2 * vb))
        }
        guard I(0) > 1 else { return 1.5 }
        var lo = 0.0, hi = 400.0 * p.ech                       // profil décroissant : dichotomie
        for _ in 0..<40 { let m = 0.5 * (lo + hi); if I(m) > 1 { lo = m } else { hi = m } }
        return max(lo / p.ech, 1.5)
    }

    // r28 : place apparente du compagnon d'un trou noir. Son globe est dessiné dans la lentille (rayons déviés), mais ses
    // aigrettes et son halo étaient posés à sa place géométrique : décalés de plusieurs fois sa largeur quand il passe
    // derrière le trou. On cherche donc, dans le plan (caméra, trou, compagnon), l'angle du rayon qui l'atteint, avec
    // le même calcul que le shader (lentille). Unités : r_s ; trou à l'origine, caméra en (-D, 0), compagnon en (Cu, Cw).
    private func passeDehors(_ D: Double, _ th: Double, _ Cu: Double, _ Cw: Double, _ pas: Int) -> Bool {
        let c = cos(th), s = sin(th), b = D * s
        if !(c > -0.3 && b < 30 && D < 5e4 && pas > 0) {        // champ faible : déviation au premier ordre
            let bm: Double = max(b, 1), z: Double = Cu * c + Cw * s, q: Double = 1 - c
            let rz: Double = (z * z + bm * bm).squareRoot(), m: Double = 0.5 * bm * bm
            let F1: Double = z + rz - m / rz, F0: Double = D * q - m / D
            let pente: Double = 0.5 * q * q * (2 + c)
            let dev: Double = (F1 - F0 - pente * (z + D * c)) / bm
            return b - dev > Cw * c - Cu * s
        }
        let av: Double = D * c > 400 ? D * c - 300 : 0         // de loin : départ à 300 rayons du trou
        var x = SIMD2<Double>(-D + av * c, av * s), v = SIMD2<Double>(c, s)
        let C = SIMD2<Double>(Cu, Cw), h2 = b * b, rC = length(C), rfin = min(max(1.2 * D, 40), 300)
        func croix(_ p: SIMD2<Double>, _ q: SIMD2<Double>) -> Double { p.x * q.y - p.y * q.x }
        var k0 = croix(C, x)
        for _ in 0..<pas {
            let r: Double = length(x), dl: Double = min(0.11 * r, 40), g: Double = 0.75 * dl * h2
            let f0: Double = g / pow(r, 5)
            v -= f0 * x
            let xn: SIMD2<Double> = x + dl * v
            let rn: Double = length(xn), f1: Double = g / pow(rn, 5)
            v -= f1 * xn
            let k1 = croix(C, xn)                              // change de signe dans la direction du compagnon
            if k1 <= 0 {
                let t: Double = k0 / (k0 - k1), q: SIMD2<Double> = x + t * (xn - x)
                return length(q) > rC
            }
            k0 = k1; x = xn
            if rn < 1 { return false }                         // avalé
            if rn > rfin && dot(x, v) > 0 {                    // sorti : fin en ligne droite, comme le shader
                let lv: Double = length(v), xu: SIMD2<Double> = x / rn
                var u: SIMD2<Double> = v / lv
                let c0: Double = dot(xu, u), vers: SIMD2<Double> = c0 * u - xu, lp: Double = length(vers)
                if lp > 1e-9 {
                    let a: Double = (1 - c0) * lv / max(b, 1e-3) / lp
                    u += a * vers
                }
                let kd = croix(C, u)
                if kd >= 0 { return true }
                let t: Double = -k0 / kd, q: SIMD2<Double> = x + t * u
                return length(q) > rC
            }
        }
        return false
    }
    // P : trou, C : compagnon par rapport au trou (repère caméra, r_s). p : sa place apparente (même distance) ; net : 1,
    // ou moins quand il est presque aligné derrière le trou (son image devient un anneau : ni croix ni halo)
    private func compagnonApparent(_ P: SIMD3<Double>, _ C: SIMD3<Double>, pas: Int) -> (p: SIMD3<Double>, net: Double) {
        let D: Double = length(P), ub: SIMD3<Double> = P / D, Cu: Double = dot(C, ub)
        let w: SIMD3<Double> = C - Cu * ub, Cw: Double = length(w)
        let t0 = atan2(Cw, D + Cu)
        if Cw < 1e-6 || t0 > 2.8 { return (P + C, 1) }
        var net = 1.0, dt = 1e-3
        if Cu > 0 {
            let tE: Double = (2 * Cu / (D * (D + Cu))).squareRoot()     // rayon de l'anneau d'Einstein
            net = lisse01((t0 / tE - 0.1) / 0.6)
            dt = max(dt, tE)
        }
        var lo = t0, hi = t0 + dt, i = 0
        while i < 12 && hi < 3 && !passeDehors(D, hi, Cu, Cw, pas) { lo = hi; dt *= 2; hi = t0 + dt; i += 1 }
        for _ in 0..<16 {
            let m = 0.5 * (lo + hi)
            if passeDehors(D, m, Cu, Cw, pas) { hi = m } else { lo = m }
        }
        let t: Double = 0.5 * (lo + hi), a: Double = sin(t) / Cw
        let dir: SIMD3<Double> = cos(t) * ub + a * w
        return (length(P + C) * dir, net)
    }

    private func cibles(_ cam: Camera, W: Int, H: Int, focale: Double, temps: Double, pinceau ph: Pinceau) -> Cible {
        var c = Cible()
        let r = reglages, v = voyage, q = qualite
        let ech = Double(H) / 1080
        let candidats = [v.ici, v.suivante, v.survol].filter { $0 >= 0 && $0 < v.dest.count }   // 0.20 : étoile frôlée
        func cadre(_ w: SIMD3<Double>) -> SIMD3<Double> { SIMD3(dot(w, cam.droite), dot(w, cam.haut), dot(w, cam.avant)) }
        func ecran(_ p: SIMD3<Double>) -> SIMD2<Double>? {       // repère caméra -> pixels (nil : derrière)
            guard p.z > 1e-9 else { return nil }
            return SIMD2(Double(W) / 2 + focale * p.x / p.z, Double(H) / 2 - focale * p.y / p.z)
        }
        // 0.15 : distance d'arrivée d'une étoile seule (même règle que destinations.txt, champ actuel)
        let tanDemiChamp = Double(W) / 2 / focale
        func vueSeule(_ Rpc: Double, _ masse: Double) -> Double {
            Rpc / sin(atan(fractionEtoile(masse, r.tailleEtoiles) * tanDemiChamp))
        }
        // ---- trou noir
        if let t = trouNoirProche(cam), r.trousNoirs > 0 {
            let i = t.i, d = v.dest[i]
            c.trou = i
            let rs = rayonTrouNoir(d.masse)
            let P = cadre(d.centre - cam.pos) / rs
            let n = v.normaleDisque(i), nc = cadre(n)
            let style = styleTrouNoir(d.masse, r.trousNoirsStyle)
            let actif = style == 1
            c.tn[0] = SIMD4<Float>(Float(P.x), Float(P.y), Float(P.z), Float(style))
            c.tn[1] = SIMD4<Float>(Float(nc.x), Float(nc.y), Float(nc.z), Float((actif ? 2.2 : 0.9) * r.trousNoirsEclat))
            c.tn[2] = SIMD4<Float>(3, actif ? 16 : 11, actif ? 0.85 : 0.35, actif ? 1.0 : 0.75)
            // compagnon : orbite inclinée de 15° sur le disque, un tour en 150 s (agrandie et accélérée, comme le trou)
            let e1 = normalize(cross(n, abs(n.z) < 0.9 ? SIMD3<Double>(0, 0, 1) : SIMD3<Double>(1, 0, 0)))
            let e2 = cross(n, e1), e2i = cos(0.26) * e2 + sin(0.26) * n
            let geante = d.compagnon.contains("géante"), naineB = d.compagnon.contains("naine blanche")
            let sousNaine = d.compagnon.contains("sous-naine")
            let rc = naineB ? 0.35 : (sousNaine ? 0.6 : (geante ? 3.0 : 1.3))
            let phO = 2 * Double.pi * (temps / 150 + Double(i) * 0.37)
            let Cc = cadre((geante ? 75.0 : 55.0) * (cos(phO) * e1 + sin(phO) * e2i))
            c.tn[3] = SIMD4<Float>(Float(Cc.x), Float(Cc.y), Float(Cc.z), Float(rc))
            let eclat: Float = naineB ? 2.2 : (sousNaine ? 2.0 : (geante ? 1.0 : 1.2))
            let col = couleurSurface(d.bv) * eclat
            c.tn[4] = SIMD4<Float>(col.x, col.y, col.z, Float(q.lentillePas))
            // 0.15 (demande d'Alex) : le compagnon est une étoile principale : surface animée (cellules, bord assombri,
            // teintes), couronne, protubérances et éjections de masse coronale, dessinées dans la lentille (déviées
            // comme lui) ; de loin, un point (tache) avec sa croix puis Roman ; de près, rayons divins ou couronne
            // d'éclipse ; reflet d'objectif. Phases selon sa distance, comptée en distances d'arrivée (x), comme
            // une étoile visitée. Taille et orbite agrandies avec le trou ; son éclat de loin : celui d'une étoile
            // de ce type (magnitude absolue supposée), à la distance où elle est dessinée.
            let rayonType = geante ? 20.0 : (naineB ? 0.01 : (sousNaine ? 0.8 : 1.0))
            let MC = geante ? 0.5 : (naineB ? 11.5 : (sousNaine ? 6.0 : 4.8))
            let posC = P + Cc                                            // repère caméra, en r_s
            let distC = max(length(posC) * rs, 1e-30)                     // pc
            let xC = distC / vueSeule(rc * rs, 1.0)
            let TC = lisse01(log10(30 / xC) / log10(12))
            let coeurC = partCoeur(xC), halosC = partHalos(xC)              // 0.16 : comme les étoiles visitées
            let fRC = max(1, rayonType / 18)
            let morphC = morphRoman(distC / fRC)
            let mAppC = MC + 5 * log10(distC / 10)
            let satC = max(lisse01((r.aigrettesMagnitude - mAppC - 4) / 6), morphC)
            let sf = surface(bv: d.bv, rayon: rayonType, graine: (Double(i) * 0.37).truncatingRemainder(dividingBy: 1),
                             temps: temps)
            let forceS = max(r.saturationHalos, 0)
            // point de loin : lumière d'une tache (même pinceau que les étoiles), cœur et premier halo, en px².
            // 0.16 : cœur effacé tôt ; halo (sursaturé) agrandi avec le disque comme celui d'une étoile visitée (sa
            // partie vive, à 0,35, juste au bord du globe) et effacé tard
            var fP = fluxTache(MC, distC, ph)
            if fP > 400 { fP = 400 * (1 + 0.25 * log(fP / 400)) }
            fP = min(fP, 3e4)
            let gP = min(max(exp2(1.3287712 * (ph.hlRef - MC) * ph.hl), 1), ph.hlMax)
            let vaT = ph.var0 + ph.h1v * gP.squareRoot()                    // variance totale du halo (px²)
            let eH = fP * ph.h1p * gP, eC = fP * max(1 - ph.h1p * gP, 0)
            let paC = eH / (2 * Double.pi * vaT)
            let saC = vaT.squareRoot() * (paC > 0.5 ? (2 * log(paC / 0.35)).squareRoot() : 0.845)
            let rdC = focale * rc / max(length(posC), 1e-9)                   // rayon du disque (px de calcul)
            let k1C = posC.z > 0 ? 1 + pow(1.05 * rdC / saC, 2) : 1
            c.cs = [SIMD4<Float>(),
                    SIMD4<Float>(sf.col.x, sf.col.y, sf.col.z, eclat),
                    sf.p,
                    SIMD4<Float>(Float(eC * (1 - coeurC)), Float(ph.var0), Float(eH * k1C * (1 - halosC)), Float(vaT * k1C)),
                    sf.r, sf.m,
                    SIMD4<Float>(Float(min(satC * forceS, 1)), Float(d.bv), Float(forceS), Float(TC))]
            // r28 : aigrettes et halo là où la lentille montre le globe (ils restaient à sa place géométrique)
            let vu = compagnonApparent(P, Cc, pas: q.lentillePas)
            if q.effets, let pc = ecran(vu.p) {
                let rpxC = focale * rc / max(length(posC), 1e-9) / ech
                let bC = lisse01((7.5 - mAppC) / 3.5) * vu.net            // éclat : une étoile faible a de petites aigrettes
                // 0.20 (demande d'Alex : comportement unifié) : sa croix grandit de 50 AL au début de Roman comme
                // celle des autres étoiles (plus pâle, donc plus courte, de loin) ; halo sursaturé avec Roman
                let p50 = 50 * PC_PAR_AL                                  // 50 AL (pc) ; 0,15330 pc = 0,5 AL
                let gC = lisse01(log10(p50 / distC) / max(log10(p50 / (0.15330 * fRC)), 0.3))
                let dC = lisse01((p50 - distC) / (0.12 * p50))
                c.fm = reflet(ecran: pc, rpx: rpxC, bv: d.bv, bleu: sf.bleu, col: sf.col, F: vu.net * max(morphC, TC), T: vu.net * TC,
                              sat: satC, wA: (1 - morphC) * (1 - halosC) * bC * dC * (0.25 + 0.75 * gC),
                              wC: morphC * (1 - halosC) * bC, halo: vu.net * min(satC * forceS, 1) * morphC * (1 - halosC),
                              croix: 0.15 + 0.85 * gC, rot: rotRoman(distC / fRC), W: W, H: H, ech: ech)
            }
            // étoiles du catalogue autour du trou (dont son compagnon, placé à l'UA près) : masquées
            c.p10 = SIMD4<Float>(Float(d.centre.x), Float(d.centre.y), Float(d.centre.z), 0.3)
            c.p11 = SIMD4<Float>(0, 100, 0, 0)
            // reflet d'objectif au point le plus chaud du disque, là où le gaz vient vers nous (à gauche ou à droite
            // de l'ombre) ; il crépite comme un néon usé. 0.9 : le GPU mesure ce point à chaque image (noyau
            // point_chaud, carré fl[3]) ; l'estimation ci-dessous (anneau de 4,1 rayons) ne sert plus que de repli.
            // Elle tournait à l'envers en 0.8 : le repère caméra (droite, haut, avant) est indirect, donc le
            // produit vectoriel change de signe ; on le calcule maintenant comme le shader, dans ce repère.
            if style <= 2 && q.effets {
                let a1 = normalize(cross(n, abs(n.z) < 0.9 ? SIMD3<Double>(0, 0, 1) : SIMD3<Double>(1, 0, 0)))
                let a2 = cross(n, a1)
                var gm = 0.0, Xm = SIMD3<Double>()
                let vv = (0.5 / 3.1).squareRoot()
                for k in 0..<64 {
                    let phi = 2 * Double.pi * Double(k) / 64
                    let rr = 4.1 * (cos(phi) * a1 + sin(phi) * a2)          // repère du ciel, en r_s
                    let X = P + cadre(rr)                                  // repère caméra, en r_s
                    let tt = normalize(cross(nc, cadre(rr))), cv = normalize(-X)
                    let g = (1 - vv * vv).squareRoot() / (1 - vv * dot(tt, cv)) * (1 - 1 / 4.1).squareRoot()
                    if g > gm { gm = g; Xm = X }
                }
                if let pe = ecran(Xm) {
                    // r28 (demande d'Alex) : ce reflet clignotait de trop loin : il ne vient qu'à l'approche (rien
                    // au-delà de 5 distances d'arrivée, tout à 1,5) et grandit avec le disque
                    let pres = lisse01(log(5 * d.vue / (t.D * rs)) / log(5 / 1.5))
                    let I = (actif ? 0.4 : 0.08) * pow(gm, 4) * neon(temps, Double(i) * 0.37, force: actif ? 1 : 0.5) * pres
                    let tf = (actif ? 12.0 : 7.0) * ech * (0.4 + 0.6 * pres)
                    c.fl[0] = SIMD4<Float>(Float(pe.x), Float(pe.y), Float(I * r.trousNoirsEclat), Float(tf))
                    c.fl[1] = actif ? SIMD4<Float>(1.0, 0.85, 0.6, 0.4) : SIMD4<Float>(1.0, 0.8, 0.75, 0.4)
                    c.fl[2] = actif ? SIMD4<Float>(0.7, 0.8, 1, 2.5) : SIMD4<Float>(0.25, 0.3, 0.8, 1.5)  // calme : rayons -50 % (0.9)
                    // 0.16 (demande d'Alex) : traînée doré cuivré orangé sursaturé pour un trou noir actif (il se
                    // nourrit : disque vif) ; bleu sursaturé pour un calme (disque bleuté)
                    let ct = actif ? traineeCuivre : traineeBleue
                    c.fl[6] = SIMD4<Float>(ct.x, ct.y, ct.z, 0)
                }
                // carré où le GPU cherche le point chaud : le cœur du disque (9 rayons) autour du trou, en pixels
                if let pt = ecran(P) {
                    let ang = asin(min(9 / max(t.D, 1), 0.95))
                    let demi = min(max(focale * tan(ang) * 1.15, 40 * ech), 0.5 * Double(max(W, H)))
                    c.fl[3] = SIMD4<Float>(i == dernierTrou ? 1 : 2, Float(pt.x), Float(pt.y), Float(demi))
                }
            }
            return c
        }
        // ---- étoiles principales : l'étoile visée et ses compagnons (0.15 : jusqu'à 3)
        // 0.12 : elle prend le relais de son point du catalogue dès que sa lumière approche du plafond de l'étoile
        // visée (100, plafond 400), au plus tard à 0,5 AL ; posée sur ce point et avec son mot (Rendu.surCatalogue),
        // le relais ne se voit pas. Étoile absente du catalogue (le Soleil) : elle est dessinée dès qu'elle est à
        // peine visible, au lieu d'apparaître d'un coup. Système : le point du catalogue porte la lumière de toutes.
        guard r.etoilesResolues > 0 else { return c }
        var et: (i: Int, dist: Double)? = nil
        for i in candidats where v.dest[i].type == "etoile" && v.dest[i].rayon > 0 && v.dest[i].mv < 50 {
            let di = v.dest[i]
            let dd = length(di.centre - cam.pos)
            let seuilRelais = di.motCatalogue != 0 ? 100 : 0.01
            let proche = dd < 0.5 * PC_PAR_AL || fluxTache(di.motCatalogue != 0 ? di.mCatalogue : di.mvEnsemble, dd, ph) > seuilRelais
            if proche && (et == nil || dd < et!.dist) { et = (i, dd) }
        }
        guard let e = et else { return c }
        let d = v.dest[e.i]
        // points du catalogue masqués : celui de l'étoile (même endroit, même mot) ; pas retrouvée : masque large ;
        // 0.15 : système : tous les points à moins de 0,05 pc (le catalogue en a un, ou un par étoile lointaine)
        if d.estSysteme {
            c.p10 = SIMD4<Float>(Float(d.centre.x), Float(d.centre.y), Float(d.centre.z), 0.05)
            c.p11 = SIMD4<Float>(0, 100, 0, 0)
        } else if d.motCatalogue != 0 {
            c.p10 = SIMD4<Float>(Float(d.centre.x), Float(d.centre.y), Float(d.centre.z), 0.003)
            c.p11 = SIMD4<Float>(Float(d.mCatalogue), 0.05, 0, 0)
        } else {
            c.p10 = SIMD4<Float>(Float(d.centre.x), Float(d.centre.y), Float(d.centre.z), 0.05)
            c.p11 = SIMD4<Float>(Float(d.mv), 1.3, 0, 0)        // 1,3 mag : Deneb (écart 1,26) masquée
        }
        struct Principale { var R, bv, mv, masse, vue: Double; var pos: SIMD3<Double>; var mot: UInt32 }
        let pos = v.positionsEtoiles(e.i, temps: temps)
        // mot de l'étoile principale : celui du catalogue (étoile seule retrouvée), sinon le sien
        let mot0 = (!d.estSysteme && d.motCatalogue != 0) ? d.motCatalogue : motEtoile(d.mv, d.bv, d.rayon)
        var ps = [Principale(R: d.rayon, bv: d.bv, mv: d.mv, masse: d.masse, vue: d.vuePropre, pos: pos[0], mot: mot0)]
        for (k, cp) in d.composantes.enumerated() where k + 1 < pos.count {
            ps.append(Principale(R: cp.rayon, bv: cp.bv, mv: cp.mv, masse: cp.masse, vue: cp.vuePropre, pos: pos[k + 1],
                                 mot: motEtoile(cp.mv, cp.bv, cp.rayon)))
        }
        // marque dans la couleur (2 bits faibles à 1, jamais dans le catalogue ni le complément) ; mots tous
        // différents : le shader reconnaît chaque étoile principale au sien (au besoin 0,001 magnitude de plus)
        for j in ps.indices {
            var m = (ps[j].mot & ~(UInt32(3) << 16)) | (UInt32(3) << 16)
            while ps[..<j].contains(where: { $0.mot == m }) { m = (m & ~UInt32(0xFFFF)) | ((m &+ 1) & 0xFFFF) }
            ps[j].mot = m
        }
        // 0.15 (demandes d'Alex) : tout se décide selon la distance, pour chaque étoile :
        //  - croix A dès 50 AL, qui grandit ; de 0,5 AL à 500 UA (× rayon / 18 pour les géantes), elle devient
        //    Roman C qui tourne (passe des taches, comme toute étoile) ;
        //  - halo de plus en plus saturé avec Roman, gardé jusqu'à la transition ;
        //  - transition T, de 30 à 2,5 distances d'arrivée (x = d / sa distance d'arrivée, qui ne dépend que de son
        //    rayon et de sa masse) : la tache (cœur, puis halos, aigrettes) s'efface pendant que le disque animé,
        //    les rayons divins ou la couronne d'éclipse apparaissent. Plus de relève surexposée (le « flash » de la
        //    0.14) : le disque n'est qu'un peu plus lumineux au début (× 2 - T), sa lumière croît toujours ;
        //  - reflet d'objectif (cœur, traînée, fantômes) avec Roman.
        // 0.16 (demandes d'Alex) : le point central (cœur de la tache) s'efface plus tôt (partCoeur) ; le halo
        // sursaturé et les aigrettes Roman restent jusqu'à 2,5 x et grandissent avec le disque (le shader les agrandit
        // selon le rayon du disque, p17, et les cache devant le globe à mesure qu'il apparaît, p18), puis s'effacent
        // de 2,5 à 1,25 x (partHalos) ; le globe cache ce qui est derrière lui (opacité selon le type).
        let forceS = max(r.saturationHalos, 0)
        for (j, s) in ps.enumerated() {
            let Rpc = s.R * RSOL_PC
            let rel = s.pos - cam.pos
            let dist = max(length(rel), 1e-30)
            let x = dist / max(s.vue, 1e-30)
            let fR = max(1, s.R / 18)
            let morph = morphRoman(dist / fR)
            let T = lisse01(log10(30 / x) / log10(12))
            let mApp = s.mv + 5 * log10(dist / 10)
            let sat = max(lisse01((r.aigrettesMagnitude - mApp - 4) / 6), morph)
            let coeur = partCoeur(x), halos = partHalos(x)
            let cc = cadre(rel) / Rpc                            // centre, en rayons de l'étoile
            let dn = length(cc)
            let rpx = focale * Rpc / dist / ech                  // rayon apparent du disque (px, à 1080 lignes)
            if halos < 0.999 {                                   // en tache, à sa position exacte (relative)
                let pv = SIMD4<Float>(Float(rel.x), Float(rel.y), Float(rel.z), Float(2 + halos))
                let rd = cc.z > 0 ? Float(rpx * ech) : 0         // rayon du disque en pixels de calcul
                switch j {
                case 0: c.p9 = pv; c.motVise = s.mot; c.p11.w = Float(coeur); c.p13.z = Float(sat)
                        c.p17.x = rd; c.p18.x = Float(T)
                case 1: c.p14 = pv; c.n2.x = s.mot; c.p16.x = Float(coeur); c.p16.z = Float(sat)
                        c.p17.y = rd; c.p18.y = Float(T)
                default: c.p15 = pv; c.n2.y = s.mot; c.p16.y = Float(coeur); c.p16.w = Float(sat)
                        c.p17.z = rd; c.p18.z = Float(T)
                }
            }
            let graine = (Double(e.i) * 0.618 + Double(j) * 0.29).truncatingRemainder(dividingBy: 1)
            let sf = surface(bv: s.bv, rayon: s.R, graine: graine, temps: temps)
            // reflet d'objectif : avec Roman (étoile très brillante) ; rayons divins ou couronne avec la transition
            // 0.20 (demande d'Alex) : comme le compagnon d'un trou noir : aigrettes Roman effilées et halo sursaturé
            // dans la passe finale (la croix reste dans la passe des taches, qui ne dessine plus leur Roman)
            if q.effets, cc.z > 0, let pc = ecran(cc) {
                let b = lisse01((7.5 - mApp) / 3.5)
                let f = reflet(ecran: pc, rpx: rpx, bv: s.bv, bleu: sf.bleu, col: sf.col, F: morph, T: T, sat: sat,
                               wA: 0, wC: morph * (1 - halos) * b, halo: min(sat * forceS, 1) * morph * (1 - halos),
                               rot: rotRoman(dist / fR), W: W, H: H, ech: ech)
                switch j {
                case 0: c.fl = f
                case 1: c.fm = f
                default: c.fn = f
                }
            }
            guard T > 0.001, cc.z > -4.5 else { continue }
            var carre = SIMD4<Float>(Float(W) / 2, Float(H) / 2, Float(max(W, H)), Float(T))
            if cc.z > 0.3 * dn, let pc = ecran(cc) {
                let th = asin(min(4.4 / dn, 1.0))                // couronne et éjections : jusqu'à 4,3 rayons
                let demi = focale * tan(min(th, 1.3)) * 1.25 + 450 * ech   // 0.12 : 450 (300) : halos éteints avant le bord
                carre = SIMD4<Float>(Float(pc.x), Float(pc.y), Float(demi), Float(T))
            }
            let kS = min(sat * forceS, 1)
            // 0.16 (demande d'Alex) : globe moins transparent pour les étoiles jaunes, blanches et bleues (et les
            // autres) ; les supergéantes rouges restent comme avant (transparentes : atmosphère immense et diffuse)
            let rougeSG = lisse01((s.bv - 1.0) / 0.4) * lisse01((s.R - 150) / 250)
            let opa = min(max(r.opaciteGlobe, 0), 1) * (1 - rougeSG)
            var dq = DisqueU(c: SIMD4<Float>(Float(cc.x), Float(cc.y), Float(cc.z), Float(min(max(r.globeBrule, 0), 2))),     // r40 : .w : globe brûlé
                             col: SIMD4<Float>(sf.col.x, sf.col.y, sf.col.z, sf.eclat * Float(2 - T)),
                             p: sf.p, e: carre, r: sf.r, m: sf.m,
                             s: SIMD4<Float>(Float(kS), Float(s.bv), Float(forceS), Float(opa)))
            // les autres étoiles du système (en rayons de celle-ci) : celle qui passe devant cache celle-ci
            var autres: [SIMD4<Float>] = []
            for (k, o) in ps.enumerated() where k != j {
                let oc = cadre(o.pos - cam.pos) / Rpc
                autres.append(SIMD4<Float>(Float(oc.x), Float(oc.y), Float(oc.z), Float(o.R / s.R)))
            }
            if autres.count > 0 { dq.o1 = autres[0] }
            if autres.count > 1 { dq.o2 = autres[1] }
            c.disques.append(dq)
        }
        return c
    }

    // 0.15 : paramètres de surface d'une étoile vue de près (struct Disque du shader : col, p, r, m), communs aux
    // étoiles visitées, à leurs compagnons et au compagnon d'un trou noir
    private struct Surface { var col: SIMD3<Float>; var eclat: Float; var p, r, m: SIMD4<Float>; var bleu: Double }
    private func surface(bv: Double, rayon: Double, graine: Double, temps: Double) -> Surface {
        let col = couleurSurface(bv)
        let bleu = lisse01((0.55 - bv) / 0.55)
        let taches = (bv > 0.45 && bv < 1.05 && rayon < 2.5) ? 1.0 : 0.0     // comme le Soleil
        let rouge = lisse01((bv - 1.25) / 0.45)
        let teinte = taches > 0 ? 0.85 : rouge
        // éclat : les étoiles froides moins poussées, sinon le rouge sature et la surface vire au jaune
        let eclat: Float = bv < 0.3 ? 2.0 : (bv > 1.6 ? 0.9 : (bv > 1.3 ? 1.0 : (taches > 0 ? 1.15 : 1.6)))
        let supergeante = rayon > 300
        // 0.14 (demande d'Alex) : la surface s'anime selon le type : bleues et blanches vite et nerveusement, en
        // motifs serrés ; jaunes et rouges lentement. Et l'étoile tourne sur elle-même (vite pour les chaudes, comme
        // dans la réalité ; lentement pour les géantes)
        let kBV = interpole(bv, [-0.1, 0.3, 0.65, 1.0, 1.5], [22, 18, 12, 11, 10])
        let cellules: Float = supergeante ? 1.8 : (rayon > 15 ? Float(4 + 5 * bleu) : Float(kBV))   // Bételgeuse : géantes
        let irreg: Float = supergeante ? 0.07 : (rayon > 15 ? 0.02 : 0)
        let vivacite = interpole(bv, [0.0, 0.3, 0.65, 1.0, 1.5], [3.0, 2.2, 1.0, 0.6, 0.4]) * (supergeante ? 1.5 : 1)
        let horloge = temps.truncatingRemainder(dividingBy: 7200) * vivacite
        let spin = interpole(bv, [0.0, 0.3, 0.65, 1.0, 1.5], [0.05, 0.04, 0.025, 0.015, 0.008])
                   * (supergeante ? 0.3 : (rayon > 15 ? 0.5 : 1))          // radians par seconde
        let couronne = taches > 0 ? 1.0 : (rouge > 0 ? 0.8 : (bleu > 0.5 ? 0.4 : 0.7))
        return Surface(col: col, eclat: eclat,
                       p: SIMD4<Float>(cellules, Float(horloge), bv > 1.0 ? 0.62 : 0.45, irreg),
                       r: SIMD4<Float>(Float((temps * spin).truncatingRemainder(dividingBy: 2 * Double.pi)),
                                       Float(taches), Float(teinte), Float(couronne)),
                       m: SIMD4<Float>(Float(graine), Float(qualite.detailEtoile), Float(1 + 0.6 * bleu), taches > 0 ? 1 : 0),
                       bleu: bleu)
    }

    // 0.15 : reflet d'objectif d'une étoile principale (passe finale, 8 vecteurs : même sens que fl0 à fl7) : cœur,
    // fantômes, traînée anamorphique (force F) ; rayons divins ou couronne d'éclipse (transition T) ; aigrettes
    // effilées wA (croix) et wC (Roman) : seulement pour le compagnon d'un trou noir (les étoiles ont les leurs
    // dans la passe des taches). Positions et tailles en pixels calculés (mises à l'échelle de l'écran ensuite).
    private func reflet(ecran pc: SIMD2<Double>, rpx: Double, bv: Double, bleu: Double, col: SIMD3<Float>, F: Double,
                        T: Double, sat: Double, wA: Double, wC: Double, halo: Double, croix: Double = 1, rot: Double,
                        W: Int, H: Int, ech: Double) -> [SIMD4<Float>] {
        let r = reglages
        var f = [SIMD4<Float>](repeating: SIMD4<Float>(), count: 8)
        let I = (0.25 + 0.6 * bleu) * F                  // plus fort pour les étoiles bleues
        f[0] = SIMD4<Float>(Float(pc.x), Float(pc.y), Float(I), Float(0.012 * Double(W)))
        let cf = 0.7 * col + 0.3 * SIMD3<Float>(0.8, 0.9, 1.0)
        f[1] = SIMD4<Float>(cf.x, cf.y, cf.z, Float(r.aigrettesAngle * Double.pi / 180))
        f[2] = SIMD4<Float>(Float(0.8 + 0.3 * bleu), Float(halo), 1, Float(rot))   // aigrettes, halo sursaturé (0.20),
                                                                                   // fantômes, rotation de Roman
        let forceS = max(r.saturationHalos, 0)
        let kS = Float(min(sat * forceS, 1))
        let cs = (0.9 * col + SIMD3<Float>(repeating: 0.1)) * (1 - kS) + teinteVive(bv, forceS) * kS
        let versCouronne = lisse01((bv - 0.2) / 1.0)
        let w0 = min(max(1.3, 0.22 * rpx), 18) * ech                     // demi-largeur à la base (px calculés)
        let L = min((170 + 1.7 * rpx) * ech, 0.95 * Double(H))
        // 0.16 (demande d'Alex) : bleu sursaturé, sauf pour les étoiles orange et rouges (B-V de 0,80 et plus :
        // types K et M) : doré cuivré orangé sursaturé
        let ctr = bv >= 0.80 ? traineeCuivre : traineeBleue
        let It = (0.10 + 0.25 * sat) * F * max(r.trainee, 0)
        let Rd = rpx * ech                                               // rayon du disque (px calculés)
        f[4] = SIMD4<Float>(Float(wA), Float(wC), Float(T * (1 - versCouronne)), Float(T * versCouronne))
        f[5] = SIMD4<Float>(cs.x, cs.y, cs.z, Float(w0))
        f[6] = SIMD4<Float>(ctr.x, ctr.y, ctr.z, Float(Rd))
        f[7] = SIMD4<Float>(Float(L), Float(It), Float(croix), 1)          // 0.20 : z = longueur de la croix (part de L)
        return f
    }

    // 0.16 (demandes d'Alex) : phases d'une étoile principale selon x = distance / sa distance d'arrivée.
    // Cœur (le point central) : effacé de 20 à 4 x, en magnitudes (8 magnitudes, puis zéro) : il pâlit et rétrécit
    // régulièrement ; en 0.15 (part T, linéaire) il restait blanc jusqu'au bout de la transition puis disparaissait
    // d'un coup. Il a disparu vers x = 9 (milieu de la transition du disque, qui va de 30 à 2,5 x).
    private func partCoeur(_ x: Double) -> Double {
        let c = lisse01(log10(20 / max(x, 1e-9)) / log10(5))
        return 1 - (1 - c) * pow(10, -3.2 * c)
    }
    // Halos et aigrettes (Roman) : entiers jusqu'à 2,5 x, effacés de 2,5 à 1,25 x (aussi en magnitudes, 2 de plus)
    private func partHalos(_ x: Double) -> Double {
        let h = lisse01(log10(2.5 / max(x, 1e-9)) / log10(2))
        return 1 - (1 - h) * pow(10, -0.8 * h)
    }

    // 0.16 : couleurs de la traînée horizontale (lumière linéaire, luminance 1)
    private var traineeBleue: SIMD3<Float> { couleurSaturee(SIMD3<Float>(0.10, 0.30, 1.0), 1.6) }
    private var traineeCuivre: SIMD3<Float> { couleurSaturee(SIMD3<Float>(1.0, 0.47, 0.10), 1.5) }

    // 0.14 (demande d'Alex) : croix A -> Roman C de 0,5 AL à 500 UA (fondu en distance logarithmique, fini à 500 UA) ;
    // rotation de Roman C : 0,22 rad par décade de distance au loin, de plus en plus lente sous 500 UA. Comme
    // morph_roman et rot_roman du shader (distances en parsecs). 0.15 : appelées avec d / max(1, rayon / 18) : pour
    // une géante, tout se passe d'autant plus loin (Bételgeuse : Roman fini à 21 000 UA, avant sa transition).
    private func morphRoman(_ d: Double) -> Double { lisse01(log10(0.15330 / max(d, 1e-12)) / 1.80103) }
    private func rotRoman(_ d: Double) -> Double { 0.22 * log10(1 + d * 206264.8 / 500) }

    // 0.14 : interpolation linéaire par morceaux (x croissants), bornée aux extrémités
    private func interpole(_ x: Double, _ xs: [Double], _ ys: [Double]) -> Double {
        if x <= xs[0] { return ys[0] }
        for k in 1..<xs.count where x <= xs[k] {
            return ys[k - 1] + (ys[k] - ys[k - 1]) * (x - xs[k - 1]) / (xs[k] - xs[k - 1])
        }
        return ys[ys.count - 1]
    }

    // 0.13 : teinte vive selon B-V, comme teinte_vive du shader (bleu profond, bleu, blanc pur, jaune doré, orangé,
    // rouge orangé, rouge profond), luminance 1
    private func teinteVive(_ bv: Double, _ force: Double) -> SIMD3<Float> {
        let b: [Double] = [-0.30, 0.00, 0.36, 0.65, 1.00, 1.40, 1.90]
        let c: [SIMD3<Float>] = [SIMD3(0.05, 0.17, 1.0), SIMD3(0.18, 0.40, 1.0), SIMD3(1, 1, 1), SIMD3(1.0, 0.64, 0.16),
                                 SIMD3(1.0, 0.52, 0.10), SIMD3(1.0, 0.30, 0.05), SIMD3(1.0, 0.10, 0.02)]
        var t = c[0]
        for k in 0..<6 where bv > b[k] {
            let f = Float(min(max((bv - b[k]) / (b[k + 1] - b[k]), 0), 1))
            t = c[k] * (1 - f) + c[k + 1] * f
        }
        let lum = SIMD3<Float>(0.2126, 0.7152, 0.0722)
        t /= dot(t, lum)
        let chroma = max(lisse01((0.32 - bv) / 0.57), lisse01((bv - 0.40) / 0.30))
        return couleurSaturee(t, Float((1 + (bv < 0.36 ? 0.5 : 0.35) * chroma) * max(force, 1)))
    }

    // 0.13 : couleur saturée, luminance gardée à 1 (S = 0 : blanc pur ; 1 : la couleur ; plus : plus franche)
    private func couleurSaturee(_ c: SIMD3<Float>, _ S: Float) -> SIMD3<Float> {
        let lum = SIMD3<Float>(0.2126, 0.7152, 0.0722), l = dot(c, lum)
        let d = simd_max(SIMD3<Float>(repeating: l) + S * (c - SIMD3<Float>(repeating: l)), SIMD3<Float>(repeating: 0))
        return d / max(dot(d, lum), 1e-4)
    }

    // ---------- filet de sécurité (qualité automatique) : une fois par seconde. r40 : c'est le régulateur de Materiel.swift
    // (même calcul que PC/commun.c) : trop lent, moins d'étoiles tout de suite ; au plancher du niveau, le niveau d'en dessous ;
    // aisé, un essai de 25 % d'étoiles en plus là où le plafond limite, puis le niveau au-dessus. Le niveau et le plafond qui
    // tiennent sont retenus pour le prochain lancement. On ne se fie pas au temps du GPU : celui d'Apple ralentit sa
    // fréquence quand il a de la marge, son temps de calcul paraît alors plein.
    private func surveiller(_ t: CFTimeInterval) {
        guard reglages.qualite < 1, !apercu else { return }
        let avant = regul.niveau
        let garder = regul.seconde(t, ips: imagesParSeconde, cible: cadence, lues: Double(nLues))
        if regul.niveau != avant { niveauQualite = max(regul.niveau, 0); changementDefinition?() }
        if garder {
            UserDefaults.standard.set(regul.niveau + 1, forKey: cleNiveau)
            UserDefaults.standard.set(regul.plafond, forKey: clePlafond)
            UserDefaults.standard.set(regul.halos, forKey: clePlafond.replacingOccurrences(of: "plafond40", with: "halos40"))
        }
    }

    // Lignes calculées au plus (la vue fixe la taille de son image ; macOS l'agrandit jusqu'à l'écran). r28 : écran de
    // 1 200 lignes au plus : ses propres lignes (à 1 080, l'agrandissement de 11 % adoucissait l'image pour rien)
    func lignesVoulues(ecran: Int) -> Int {
        let m = reglages.definitionMax > 0 ? Int(reglages.definitionMax) : Int.max
        let q = qualite.lignes >= 1080 && ecran <= 1200 ? max(ecran, 1080) : qualite.lignes
        return max(min(q, m), 120)
    }

    // Journal (app de test seulement) : une ligne toutes les 10 s dans journal.txt, à côté de reglages.txt.
    // Pour comparer les machines (et, plus tard, la version Mac OS 9 de ShapeShiftShaver).
    private func ecrireJournal(_ t: CFTimeInterval) {
        guard estApp, !apercu, t - tJournal >= 10, let dossier = ressources.dossier else { return }
        tJournal = t
        if journal == nil {
            let u = dossier.appendingPathComponent("journal.txt")
            if !FileManager.default.fileExists(atPath: u.path) {
                FileManager.default.createFile(atPath: u.path, contents: nil)
            }
            journal = try? FileHandle(forWritingTo: u)
            journal?.seekToEndOfFile()
            let v = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "?"        // r35 : disait toujours « r24 »
            let entete = "\n# GaiaVoyage r\(v), jeu \(jeu.nom) — \(materiel.nom), \(materiel.coeurs) cœurs graphiques, puissance estimée "
                + String(format: "%.2f", materiel.puissance) + ", catalogue \(ciel.nEtoiles) étoiles, \(etatGaz)\n"
                + "# date heure ; niveau ; images/s ; GPU ms (étoiles + nébuleuses + final) ; étoiles lues ; lignes ; taches ; étape\n"
            journal?.write(entete.data(using: .utf8)!)
        }
        let (e, n, f, _, taches, lues) = mesures()
        let df = DateFormatter(); df.dateFormat = "yyyy-MM-dd HH:mm:ss"
        let l = "\(df.string(from: Date())) ; \(regul.niveau + 1) ; " + String(format: "%.1f", imagesParSeconde)
            + " ; " + String(format: "%.1f + %.1f + %.1f", e, n, f) + " ; \(lues) ; \(lignesCalculees) ; \(taches) ; "
            + voyage.etape() + "\n"
        journal?.write(l.data(using: .utf8)!)
    }

    func draw(in view: MTKView) {
        let maintenant = CACurrentMediaTime()
        if regul.finEchauffement == 0 { regul.finEchauffement = maintenant + 6 }   // chargement, premières images : on attend
        // intervalle réel entre deux images : s'il double, le flou de bouger double aussi
        if tPrec > 0 && maintenant - tPrec > 3 {                       // r39 : reprise après une pause : on recompte
            compteur = 0; tCompteur = maintenant; regul.finEchauffement = max(regul.finEchauffement, maintenant + 3)
        }
        let dt = tPrec == 0 ? 1.0 / 30 : min(max(maintenant - tPrec, 1.0 / 240), 0.1)
        tPrec = maintenant
        compteur += 1
        if maintenant - tCompteur >= 1 {
            imagesParSeconde = Double(compteur) / (maintenant - tCompteur); compteur = 0; tCompteur = maintenant
            surveiller(maintenant)
            ecrireJournal(maintenant)
        }
        if !enPause { voyage.avance(dt) }
        let temps = maintenant - debut
        let cam = secouer(voyage.camera(), temps)            // 0.8 : vibration près d'un trou noir actif
        var av = (voyage.saut || enPause) ? cam : (camPrec ?? cam)
        voyage.saut = false
        camPrec = cam
        // obturateur < 1 : la pose ne couvre qu'une partie de l'intervalle entre deux images
        let o = min(max(reglages.obturateur, 0), 1)
        av.pos = cam.pos + (av.pos - cam.pos) * o
        av.avant = normalize(cam.avant + (av.avant - cam.avant) * o)
        av.droite = normalize(cam.droite + (av.droite - cam.droite) * o)
        av.haut = cross(av.droite, av.avant)

        // image : We × He pixels (0.8 : lignes_voulues au plus, comme en 0.6 ; macOS l'agrandit jusqu'à l'écran) ;
        // les étoiles sont calculées à la même définition (W × H)
        let We = Int(view.drawableSize.width), He = Int(view.drawableSize.height)
        guard We > 0, He > 0, let p = preparer(cam: cam, av: av, temps: temps, maintenant: maintenant, W: We, H: He, hors: nil)
        else { return }
        var uf = p.uf

        // ---------- passe 2 : lumière -> valeurs d'écran
        guard let cmdF = file.makeCommandBuffer() else { return }
        pointChaud(cmdF, &uf)
        guard let rpd = view.currentRenderPassDescriptor, let drawable = view.currentDrawable,
              let enc = cmdF.makeRenderCommandEncoder(descriptor: rpd) else { cmdF.commit(); return }
        enc.setRenderPipelineState(pipeFinal)
        lierFinale(enc, &uf, avecNebuleuses: p.avecNebuleuses)
        enc.setFragmentTexture(texte.texture ?? textureVide, index: 1)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        enc.endEncoding()
        mesurer(cmdF, 2)
        cmdF.present(drawable)
        cmdF.commit()
    }

    // 0.20 : réglages d'une image calculée hors ligne (tournage des vidéos, Tournage.swift)
    struct HorsLigne {
        var champ: Double                 // champ horizontal (degrés)
        var gigue = SIMD2<Float>()        // décalage du pixel (px) : lissage de la lentille d'un trou noir
        var sousImage: UInt32 = 0         // numéro de sous-image : bruit du calcul des nébuleuses
        var basTexte: Float = 0           // hauteur laissée sous le texte (px) : bandeau, marge des Shorts
        var texte = true                  // annonces (nom, distance qui reste)
    }

    // Une image : étoiles (calcul, taches), nébuleuses, texte, uniformes de la passe finale. Les passes des étoiles et
    // des nébuleuses partent au GPU ; la passe finale est faite par l'appelant (écran, ou sous-image du tournage).
    // Hors ligne (0.20) : le niveau de qualité le plus haut, tout le catalogue (aucun budget : rien ne change d'une
    // image à l'autre), nébuleuses à demi-définition entière, champ donné.
    private func preparer(cam: Camera, av: Camera, temps: Double, maintenant: CFTimeInterval, W: Int, H: Int,
                          hors: HorsLigne?) -> (uf: UniformesFinal, avecNebuleuses: Bool, objet: Cible, focale: Double)? {
        let (We, He) = (W, H)
        let q = hors == nil ? qualite : Niveau.table[Niveau.table.count - 1]
        if hdr == nil || hdr!.width != W || hdr!.height != H || acc == nil {
            hdr = nil; acc = nil; neb = nil                    // libérés avant d'en créer d'autres
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba16Float, width: W, height: H, mipmapped: false)
            d.usage = [.renderTarget, .shaderRead]; d.storageMode = .private
            hdr = device.makeTexture(descriptor: d)
            acc = device.makeBuffer(length: W * H * 12, options: .storageModePrivate)   // 100 Mo en 2160 lignes
            lignesCalculees = H
        }
        // nébuleuses : lumière douce, demi-définition au plus, selon le niveau de qualité (tournage : demi-définition)
        // r34 : le gaz coûte bien moins qu'un calcul en volume : deux fois plus de lignes, jusqu'à la définition de l'image
        let avecGaz = gaz != nil && reglages.nebuleusesGaz > 0
        let hn = avecGaz ? (hors != nil ? H : max(min(H, 2 * max(q.nebLignes, 120)), 1))
                         : hors != nil ? max((H + 1) / 2, 1) : max(min((H + 1) / 2, max(q.nebLignes, 120)), 1)
        if neb == nil || neb!.height != hn {
            let wn = max(Int((Double(W) * Double(hn) / Double(H)).rounded()), 1)
            let dn = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba16Float, width: wn, height: hn, mipmapped: false)
            dn.usage = [.renderTarget, .shaderRead]; dn.storageMode = .private
            neb = device.makeTexture(descriptor: dn)
        }
        guard let hdr = hdr, let acc = acc, let cmd = file.makeCommandBuffer() else { return nil }

        // ---------- exposition : une étoile de la magnitude limite donne juste le « seuil » au centre de sa tache.
        // Luminosité (flèches) : exposition × 1,25 par cran, et gamma × 0,97 appliqué à la fin ; les seuils de
        // dessin suivent (seuil en lumière = seuil^(1/gamma)), sinon des bords de halos apparaîtraient.
        let r = reglages
        // 0.7 : les tailles en pixels (cœur, halos, diamètres, aigrettes) sont réglées pour 1080 lignes ; elles
        // suivent la définition de calcul, pour que l'image garde le même aspect une fois ramenée à l'écran.
        let ech = Double(H) / 1080
        let gamma = pow(0.97, Double(niveau))
        let seuilLin = pow(r.seuil, 1 / gamma)
        let sigma = r.sigmaCoeur * ech
        let var0 = sigma * sigma + 1.0 / 12                   // + 1/12 : intégration sur la surface du pixel
        // exposition fixée à 1080 lignes, puis × ech² : chaque étoile garde la même lumière une fois ramenée à
        // l'écran (le ciel et les nébuleuses, mesurés par pixel, ne changent pas non plus)
        let var0Ref = r.sigmaCoeur * r.sigmaCoeur + 1.0 / 12
        let expoRef = r.seuil * 2 * Double.pi * var0Ref / pow(10, -0.4 * r.magnitudeLimite) * pow(1.25, Double(niveau))
        let expo = expoRef * ech * ech
        let focale = Double(W) * 0.5 / tan((hors?.champ ?? r.champ) * Double.pi / 360)
        let focaleE = focale * Double(We) / Double(W)            // la même, en pixels de l'écran
        // complément : grille de cellules qui couvre la sphère autour de la caméra
        let cellule = max(r.complementCelluleAL, 5) * PC_PAR_AL
        let rayonC = max(r.complementRayonAL, 1) * PC_PAR_AL
        let demiGrille = r.complement > 0 && q.complement > 0 ? min(Int(ceil(rayonC / cellule)) + 1, 40) : 0
        let p0 = SIMD4<Float>(Float(W), Float(H), Float(focale), Float(expo))
        let p1 = SIMD4<Float>(Float(seuilLin), Float(var0), Float(r.halo1Poids), Float(pow(r.halo1Sigma * ech, 2)))
        let p2 = SIMD4<Float>(Float(r.halo2Poids), Float(pow(r.halo2Sigma * ech, 2)), Float(r.gainDiffus), Float(r.saturation))
        // part « brillante » : si la liste des taches déborde (luminosité poussée), les étoiles juste visibles
        // passent en simples points ; elle revient en douceur (une décision toutes les 4 images : le compte du GPU
        // arrive avec 2 ou 3 images de retard)
        if hors == nil && image % 4 == 0 {               // (tournage : liste assez grande, seuil fixe)
            verrou.lock(); let nt = nTaches; verrou.unlock()
            let cibleT = min(capaciteTaches, q.taches)       // r26 : plafond des taches aux niveaux 0 à 3
            if nt > cibleT * 9 / 10 { partBrillante = min(partBrillante * 1.3, 2000) }
            else if nt < cibleT * 4 / 10 { partBrillante = max(partBrillante / 1.15, 1.0) }   // r24 : 1 (avant 0,15) :
                                             // tache complète seulement pour une étoile qui se voit ; les autres : points
        }
        let p3 = SIMD4<Float>(Float(r.tailleRefAL * PC_PAR_AL * ech), Float(r.diametreMax * ech), Float(400 * ech),
                              Float(hors != nil ? 0.15 : partBrillante))   // tournage : comme avant
        let p4 = SIMD4<Float>(Float(r.haloLum), Float(r.haloLumRef), Float(r.haloLumMax), Float(r.contraste))
        let p5 = SIMD4<Float>(q.effets ? Float(r.aigrettes) : 0, Float(r.aigrettesLongueur * ech), Float(r.aigrettesMagnitude),
                              Float(r.aigrettesAngle * Double.pi / 180))
        // ---------- étoiles du catalogue lues à cette image (au plus etoiles_max)
        let margeHalo = 400.0 * ech                                // rayon maximal d'une tache (px), = p3.z
        let tanX = (Double(W) * 0.5 + margeHalo) / focale, tanY = (Double(H) * 0.5 + margeHalo) / focale
        var mBase = -2.5 * log10(K0 * seuilLin / expoRef)           // magnitude absolue limite vue à 10 pc (écran)
        // r40 (Alex : des chutes d'images par seconde « au moment de tourner la caméra ») : pendant un virage chaque étoile s'étale en une
        // traînée, et sa lumière avec : les plus faibles passent sous le seuil visible mais coûtaient autant, et plus. On ne les lit
        // plus : la magnitude limite recule de ce que la traînée leur fait perdre (aux 4/5, par prudence). En vol droit : rien ne change.
        if hors == nil {
            let trainee = focale * acos(min(max(dot(cam.avant, av.avant), -1), 1))
            mBase -= 2.0 * log10(max(trainee / (2 * Double.pi * var0).squareRoot(), 1))
        }
        let voulu = r.etoilesMax > 0 ? min(r.etoilesMax, regul.plafond) : regul.plafond      // r40 : le plafond se règle seul
        let budget = hors != nil ? ciel.nEtoiles : min(Int(min(max(voulu.isFinite ? voulu : 4e6, 1e5), 2e9)), ciel.nEtoiles)
        enVol.wait()                     // la copie de la sélection écrite 3 images plus tôt n'est plus lue par le GPU
        let sel = selections[Int(image % 3)], lu = lueurs[Int(image % 3)]
        let vueC = Vue(focale: focale, expo: expo, seuilLin: seuilLin, var0: var0, hauteur: Double(H))
        let (nSel, lues, k, nLueurs) = choisirFeuilles(cam, av, tanX: tanX, tanY: tanY, mBase: mBase,
                                                       gainDiffus: r.gainDiffus, budget: budget, vue: vueC,
                                                       dans: sel, lueurs: lu)
        verrou.lock(); nLues = lues; verrou.unlock()
        let pinceau = Pinceau(expo: expo, seuilLin: seuilLin, var0: var0, ech: ech,
                              h1p: r.halo1Poids, h1v: pow(r.halo1Sigma * ech, 2), h2p: r.halo2Poids,
                              h2v: pow(r.halo2Sigma * ech, 2), hl: r.haloLum, hlRef: r.haloLumRef, hlMax: r.haloLumMax,
                              contraste: r.contraste, tailleRef: r.tailleRefAL * PC_PAR_AL * ech, dMax: r.diametreMax * ech)
        let objet = cibles(cam, W: W, H: H, focale: focale, temps: temps, pinceau: pinceau)
        let p6 = SIMD4<Float>(q.effets ? Float(r.reflets) : 0, Float(r.refletsMagnitude), Float(k * ech * ech), Float(r.rougeur))
        let p7 = SIMD4<Float>(Float(cellule), Float(rayonC),
                              ciel.densiteLocale * Float(r.complement * q.complement * jeu.complement), ciel.catalogueLimite)
        let p8 = SIMD4<Float>(Float(r.extinctionKpc / 1000), ciel.partNainesBlanches, ciel.precisionFaibles,
                              ciel.precisionBrillantes)
        let n0 = SIMD4<UInt32>(UInt32(lues), UInt32(capaciteTaches), UInt32(Ciel.maxComplement), UInt32(demiGrille))
        let n1 = SIMD4<UInt32>(UInt32(nSel), UInt32(W), UInt32(H), objet.motVise)
        var n2 = objet.n2
        n2.w = UInt32(min(max(temps - tReflets, 0), 0.1) * 1e6); tReflets = temps       // r36 : microsecondes depuis l'image d'avant (reflets)
        // r23 : halos selon les règles du jeu (plus bleue que, plus lumineuse que, plus brillante à l'écran que),
        // sauf halos_jeu = 0 (toutes les étoiles, comme avant) ; bulles du jeu les plus proches de la caméra
        let hj = r.halosJeu > 0
        let bl = jeu.bullesProches(cam.pos)
        // r40 : moins de halos quand la performance manque (crans du régulateur) : à chaque cran, il faut une étoile plus bleue d'une
        // demi-unité de B-V, ou plus brillante de 0,8 magnitude. Même calcul : PC/rendu.c.
        var hbv = hj ? jeu.haloBV : 9, hmag = q.halosBrillantes ? 3 : (hj ? jeu.haloMag : -99)
        if regul.halos > 0 { hbv = min(hbv, 1.8) - 0.5 * regul.halos; if hmag > -50 { hmag -= 0.8 * regul.halos } }
        var u = Uniformes(
            pos: f4(cam.pos), droite: f4(cam.droite), haut: f4(cam.haut), avant: f4(cam.avant),
            posAv: f4(av.pos), droiteAv: f4(av.droite), hautAv: f4(av.haut), avantAv: f4(av.avant),
            p0: p0, p1: p1, p2: p2, p3: p3, p4: p4, p5: p5, p6: p6, p7: p7, p8: p8,
            p9: objet.p9, p10: objet.p10,
            p11: SIMD4<Float>(objet.p11.x, objet.p11.y, Float(ech), objet.p11.w),
            p12: SIMD4<Float>(Float(cam.pos.x - av.pos.x), Float(cam.pos.y - av.pos.y), Float(cam.pos.z - av.pos.z),
                              Float(neb?.height ?? (H + 1) / 2)),
            n0: n0, n1: n1,
            p13: SIMD4<Float>(Float(q.halosBrillantes ? -9 : hbv), Float(max(r.saturationHalos, 0)), objet.p13.z,
                              Float(q.halosBrillantes || hj ? (q.halosBrillantes ? -99 : jeu.haloAbsolue) : -99)),
            p14: objet.p14, p15: objet.p15, p16: objet.p16, n2: n2,
            p17: SIMD4<Float>(objet.p17.x, objet.p17.y, objet.p17.z, Float((hors?.sousImage ?? 0) % 65536)),
            p18: SIMD4<Float>(objet.p18.x, objet.p18.y, objet.p18.z, Float(hmag)),
            p19: SIMD4<Float>(Float(jeu.compMag), Float(jeu.compSoleil), Float(jeu.compAbsolue), Float(jeu.compBulle)),
            b0: bl[0], b1: bl[1], b2: bl[2], b3: bl[3])
        let tailleU = MemoryLayout<Uniformes>.stride
        let st = stats[Int(image % 3)]

        // ---------- le gaz des nébuleuses (r34), du fond vers l'avant ; r36 : avant les étoiles, que sa poussière éteint (passe, GaiaVoyage.metal)
        var avecNebuleuses = false, gazPris = false
        if avecGaz, let g = gaz, let cible = neb, r.nebuleuses > 0, q.nebLignes > 0 {
            gazPris = true
            let (taches, n, devant) = g.image(Int(image % 4), cam, Double(W), Double(H), focale: focale,
                                              eclat: r.nebuleuses / 12 * pow(1.25, Double(niveau) - 6), part: hors != nil ? 1 : min(1, q.nebPas / 128),
                                              calques: max(1, Jeu.noms.firstIndex(of: jeu.nom) ?? 1))
            let pn = MTLRenderPassDescriptor()
            pn.colorAttachments[0].texture = cible
            pn.colorAttachments[0].loadAction = .clear
            pn.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
            pn.colorAttachments[0].storeAction = .store
            if n > 0, let cmdN = file.makeCommandBuffer(), let enc = cmdN.makeRenderCommandEncoder(descriptor: pn) {
                u.haut.w = Float(devant.x); u.avant.w = Float(devant.y)
                enc.setRenderPipelineState(pipeGaz)
                enc.setVertexBytes(&u, length: tailleU, index: 1)
                enc.setVertexBuffer(taches, offset: 0, index: 3)
                enc.setFragmentTexture(g.texture, index: 0)
                enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: n)
                enc.endEncoding()
                avecNebuleuses = true
                mesurer(cmdN, 1)
                cmdN.commit()                                            // avant cmd : l'ordre des envois est celui du GPU
            }
        }

        // ---------- lumière des étoiles faibles remise à zéro
        if let b = cmd.makeBlitCommandEncoder() {
            b.fill(buffer: acc, range: 0..<acc.length, value: 0)
            b.endEncoding()
        }
        // ---------- calcul : compteurs à zéro, complément procédural, tri des étoiles
        if let c = cmd.makeComputeCommandEncoder() {
            c.setComputePipelineState(calcRaz)
            c.setBuffer(args, offset: 0, index: 0)
            c.setBytes(&u, length: tailleU, index: 1)
            c.dispatchThreads(MTLSize(width: 1, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 1, height: 1, depth: 1))
            if demiGrille > 0 {
                let cote = 2 * demiGrille + 1
                c.setComputePipelineState(calcComplement)
                c.setBuffer(comp, offset: 0, index: 0)
                c.setBuffer(args, offset: 0, index: 1)
                c.setBytes(&u, length: tailleU, index: 2)
                c.setBuffer(ciel.fdl, offset: 0, index: 3)
                c.dispatchThreads(MTLSize(width: cote * cote * cote, height: 1, depth: 1),
                                  threadsPerThreadgroup: MTLSize(width: 64, height: 1, depth: 1))
            }
            // un fil par étoile lue, un par place du complément (ceux de trop s'arrêtent aussitôt), 3 pour les étoiles
            // principales (0.15 : l'étoile visée et ses compagnons)
            let fils = lues + Ciel.maxComplement + 3
            if fils > 0 {
                c.setComputePipelineState(calcTri)
                c.setBuffer(ciel.etoiles, offset: 0, index: 0)
                c.setBuffer(args, offset: 0, index: 1)
                c.setBytes(&u, length: tailleU, index: 2)
                c.setBuffer(brillantes, offset: 0, index: 3)
                c.setBuffer(listeAigrettes, offset: 0, index: 4)
                c.setBuffer(listeReflets, offset: 0, index: 5)
                c.setBuffer(acc, offset: 0, index: 6)
                c.setBuffer(ciel.lut, offset: 0, index: 7)
                c.setBuffer(ciel.feuillesGPU, offset: 0, index: 8)
                c.setBuffer(sel, offset: 0, index: 9)
                c.setBuffer(comp, offset: 0, index: 10)
                c.setBuffer(ciel.rayons, offset: 0, index: 11)
                c.setBuffer(ciel.tablesGPU, offset: 0, index: 12)          // 0.11 : magnitude d'après le rang
                c.setTexture(neb ?? noir, index: 0)
                let groupe = min(calcTri.maxTotalThreadsPerThreadgroup, 256)
                c.dispatchThreads(MTLSize(width: fils, height: 1, depth: 1),
                                  threadsPerThreadgroup: MTLSize(width: groupe, height: 1, depth: 1))
            }
            c.setComputePipelineState(calcBorner)
            c.setBuffer(args, offset: 0, index: 0)
            c.setBytes(&u, length: tailleU, index: 1)
            c.dispatchThreads(MTLSize(width: 1, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 1, height: 1, depth: 1))
            c.endEncoding()
        }

        // ---------- passe 1 : accumulation de la lumière
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = hdr
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
        pass.colorAttachments[0].storeAction = .store
        if let enc = cmd.makeRenderCommandEncoder(descriptor: pass) {
            enc.setVertexBytes(&u, length: tailleU, index: 1)
            enc.setVertexBuffer(ciel.lut, offset: 0, index: 2)
            enc.setVertexTexture(neb ?? noir, index: 0)
            if ciel.nGalaxies > 0 {
                enc.setRenderPipelineState(pipeGalaxies)
                enc.setVertexBuffer(ciel.galaxies, offset: 0, index: 0)
                enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: ciel.nGalaxies)
            }
            if nLueurs > 0 {                                             // lueurs des étoiles non lues
                enc.setRenderPipelineState(pipeLueurs)
                enc.setVertexBuffer(lu, offset: 0, index: 3)
                enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: nLueurs)
            }
            enc.setRenderPipelineState(pipeEtoiles)                      // étoiles brillantes : taches
            enc.setVertexBuffer(brillantes, offset: 0, index: 3)
            enc.drawPrimitives(type: .triangleStrip, indirectBuffer: args, indirectBufferOffset: 16)
            enc.setRenderPipelineState(pipeAigrettes)                    // aigrettes
            enc.setVertexBuffer(listeAigrettes, offset: 0, index: 3)
            enc.drawPrimitives(type: .triangleStrip, indirectBuffer: args, indirectBufferOffset: 32)
            enc.setRenderPipelineState(pipeReflets)                      // reflets d'objectif
            enc.setVertexBuffer(listeReflets, offset: 0, index: 3)
            enc.drawPrimitives(type: .triangleStrip, indirectBuffer: args, indirectBufferOffset: 48)
            if !objet.disques.isEmpty {                                  // étoiles résolues (0.7 ; 0.15 : jusqu'à 3)
                enc.setRenderPipelineState(pipeDisque)
                enc.setFragmentBytes(&u, length: tailleU, index: 1)
                for var dq in objet.disques {
                    enc.setVertexBytes(&dq, length: MemoryLayout<DisqueU>.stride, index: 4)
                    enc.setFragmentBytes(&dq, length: MemoryLayout<DisqueU>.stride, index: 4)
                    enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4)
                }
            }
            enc.endEncoding()
        }
        if let b = cmd.makeBlitCommandEncoder() {                        // compteurs, pour le titre de la fenêtre
            b.copy(from: args, sourceOffset: 0, to: st, destinationOffset: 0, size: 80)
            b.endEncoding()
        }
        mesurer(cmd, 0, stats: st)
        cmd.addCompletedHandler { [weak self] _ in self?.enVol.signal() }   // après la lecture des compteurs
        cmd.commit()

        // ---------- passe 1 bis : nébuleuses calculées en volume (nebuleuses_gaz = 0), à demi-résolution (4 fois moins de rayons)
        if !gazPris, let nebs = nebuleuses, let cible = neb, r.nebuleuses > 0, q.nebLignes > 0, let cmdN = file.makeCommandBuffer() {
            let tanX = Double(W) * 0.5 / focale, tanY = Double(H) * 0.5 / focale
            let visibles = nebs.liste.filter { Nebuleuses.visible($0.sphereCentre, $0.sphereRayon, cam, tanX: tanX, tanY: tanY) }
            let pn = MTLRenderPassDescriptor()
            pn.colorAttachments[0].texture = cible
            pn.colorAttachments[0].loadAction = .clear
            pn.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
            pn.colorAttachments[0].storeAction = .store
            if !visibles.isEmpty, let enc = cmdN.makeRenderCommandEncoder(descriptor: pn) {
                enc.setRenderPipelineState(pipeNebuleuse)
                enc.setFragmentBytes(&u, length: tailleU, index: 0)
                enc.setFragmentTexture(nebs.bruit, index: 1)
                for nb in visibles {
                    var p = nb.p
                    // éclat physique (calibré vue de la Terre) × renfort, à la même exposition que les étoiles
                    p.rendu.x = Float(r.nebuleuses * expo / (focale * focale))
                    p.rendu.y = Float(hors != nil ? 192 : min(max(min(r.nebuleusesPas, q.nebPas), 16), 512))
                    enc.setFragmentBytes(&p, length: MemoryLayout<ParamNebuleuse>.stride, index: 1)
                    enc.setFragmentTexture(nb.image, index: 0)
                    enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                }
                enc.endEncoding()
                avecNebuleuses = true
                mesurer(cmdN, 1)
            }
            cmdN.commit()
        }
        if !avecNebuleuses { verrou.lock(); msNebuleuses *= 0.94; verrou.unlock() }

        // ---------- texte (mis à jour 4 fois par seconde au plus) ; message de la luminosité ou de la traversée
        let echelle = CGFloat(He) / 1080
        let avecTexte = hors.map { $0.texte && r.texte > 0 } ?? (texteVisible && !apercu && r.texte > 0)
        let avecMessage = hors == nil && maintenant < finMessage && !apercu
        if (avecTexte || avecMessage) && (maintenant - tTexte > 0.25 || maintenant < tTexte) {
            tTexte = maintenant
            // 0.20 : économiseur et tournage : nom et distance qui reste, seuls
            var l = avecTexte ? voyage.lignes(complet: estApp && hors == nil) : []
            if avecMessage { l.append(message) }
            // r26 : à l'écran, les annonces sont dessinées par AppKit à la définition de l'écran (vue Annonces)
            if hors == nil && surAnnonces != nil { lignesAnnonces = l }
            else { texte.maj(l, corps: CGFloat(r.tailleTexte) * echelle, device: device) }
        }
        let marge = Float(28 * echelle)
        var opacite: Float = 0
        if hors == nil, let sa = surAnnonces {
            sa(lignesAnnonces, (avecTexte || avecMessage) ? 0.85 * (avecMessage ? 1 : Double(voyage.opaciteTexte)) : 0)
        } else if (avecTexte || avecMessage) && texte.texture != nil {
            opacite = Float(0.85 * (avecMessage ? 1 : voyage.opaciteTexte))
        }
        let n = Float(image % 65536)
        // ---------- Voie lactée : gain = échelle de la carte × surface d'un pixel (degrés carrés) × exposition × réglage
        // 0.6 : la lueur suit la luminosité avec voie_lactee_decalage crans de moins (-2 : moins vive, gamma plus
        // creusé), pour que les étoiles ressortent ; les étoiles et les nébuleuses ne changent pas.
        var gainVL: Float = 0, lod: Float = 0, fondu: Float = 0
        var oVL = SIMD3<Double>()
        let gammaVL = pow(0.97, Double(niveau) + r.voieLacteeDecalage)
        if let vl = voieLactee, r.voieLactee > 0 {
            let degParPixel = 180 / (Double.pi * focale)
            gainVL = Float(ECHELLE_VL * degParPixel * degParPixel * expo * pow(1.25, r.voieLacteeDecalage) * r.voieLactee)
            lod = Float(max(0, log2((1 / focaleE) / (2 * Double.pi / Double(vl.width)))))  // pixel d'écran / texel
            oVL = cam.pos / (max(r.voieLacteeRayonAL, 1000) * PC_PAR_AL)                    // en rayons de la sphère
            fondu = Float(min(max((0.98 - length(oVL)) / 0.08, 0), 1))                       // hors de la sphère : rien
        }
        let bas = hors?.basTexte ?? Float(bandeauVisible ? 0.055 * Double(He) : 0)   // le texte remonte au-dessus du bandeau
        // centre galactique (0.9) : niveau de détail = pixel d'écran / pixel de la texture
        let lodCentre = Float(max(0, log2((1 / focaleE) / (centre?.texel ?? 1))))
        var uf = UniformesFinal(
            p0: SIMD4<Float>(n, opacite, Float(We), Float(He)),
            texte: SIMD4<Float>(marge, Float(He) - marge - bas - Float(texte.hauteur), Float(texte.largeur), Float(texte.hauteur)),
            p1: SIMD4<Float>(Float(gamma), Float(focaleE), gainVL, lod),
            droite: SIMD4<Float>(Float(cam.droite.x), Float(cam.droite.y), Float(cam.droite.z), Float(r.voieLacteeCouleur)),
            haut: SIMD4<Float>(Float(cam.haut.x), Float(cam.haut.y), Float(cam.haut.z), Float(gammaVL)),
            avant: SIMD4<Float>(Float(cam.avant.x), Float(cam.avant.y), Float(cam.avant.z),
                                Float(temps.truncatingRemainder(dividingBy: 3600))),
            pos: SIMD4<Float>(Float(oVL.x), Float(oVL.y), Float(oVL.z), fondu),
            ha: SIMD4<Float>(halpha == nil || !q.halpha ? 0 : Float(max(r.halpha, 0)),
                             halpha == nil ? 0 : lod - Float(log2(Double(voieLactee?.width ?? 1) / Double(halpha!.width))),
                             Float(W), Float(H)),                      // ha.zw : définition de calcul
            tn0: objet.tn[0], tn1: objet.tn[1], tn2: objet.tn[2], tn3: objet.tn[3], tn4: objet.tn[4],
            fl0: q.effets ? objet.fl[0] : SIMD4<Float>(), fl1: objet.fl[1], fl2: objet.fl[2],   // niveau 1 : pas de reflet
            fl3: q.effets && objet.fl[0].z > 0 ? objet.fl[3] : SIMD4<Float>(),
            cg0: SIMD4<Float>(centre?.h1 ?? SIMD3<Float>(), lodCentre), cg1: SIMD4<Float>(centre?.h2 ?? SIMD3<Float>(), Float(r.centreGalactique)),
            cg2: SIMD4<Float>(centre?.c ?? SIMD3<Float>(), centre != nil && r.centreGalactique > 0 ? 1 : 0),
            fl4: q.effets ? objet.fl[4] : SIMD4<Float>(), fl5: objet.fl[5], fl6: objet.fl[6],
            fl7: q.effets ? objet.fl[7] : SIMD4<Float>(),
            fm0: q.effets ? objet.fm[0] : SIMD4<Float>(), fm1: objet.fm[1], fm2: objet.fm[2], fm3: SIMD4<Float>(),
            fm4: objet.fm[4], fm5: objet.fm[5], fm6: objet.fm[6], fm7: objet.fm[7],
            fn0: q.effets ? objet.fn[0] : SIMD4<Float>(), fn1: objet.fn[1], fn2: objet.fn[2], fn3: SIMD4<Float>(),
            fn4: objet.fn[4], fn5: objet.fn[5], fn6: objet.fn[6], fn7: objet.fn[7],
            cs0: objet.cs[0], cs1: objet.cs[1], cs2: objet.cs[2], cs3: objet.cs[3], cs4: objet.cs[4], cs5: objet.cs[5],
            cs6: objet.cs[6], hors: SIMD4<Float>(hors?.gigue.x ?? 0, hors?.gigue.y ?? 0, 0, 0))
        // 0.13 : étoiles principales : pixels calculés -> pixels de l'écran (0.15 : les trois reflets)
        let kE = Float(We) / Float(W)
        if uf.fl7.w > 0.5 {
            uf.fl0.x *= kE; uf.fl0.y *= kE; uf.fl0.w *= kE; uf.fl5.w *= kE; uf.fl6.w *= kE; uf.fl7.x *= kE; uf.fl7.z *= kE
        }
        if uf.fm7.w > 0.5 {
            uf.fm0.x *= kE; uf.fm0.y *= kE; uf.fm0.w *= kE; uf.fm5.w *= kE; uf.fm6.w *= kE; uf.fm7.x *= kE; uf.fm7.z *= kE
        }
        if uf.fn7.w > 0.5 {
            uf.fn0.x *= kE; uf.fn0.y *= kE; uf.fn0.w *= kE; uf.fn5.w *= kE; uf.fn6.w *= kE; uf.fn7.x *= kE; uf.fn7.z *= kE
        }
        image &+= 1
        dernierTrou = objet.trou                     // autre trou noir à l'image suivante : point chaud refait sans lissage
        return (uf, avecNebuleuses, objet, focale)
    }

    // 0.9 : point le plus brillant du disque d'un trou noir (64 × 64 rayons), lu par la passe finale
    private func pointChaud(_ cmdF: MTLCommandBuffer, _ uf: inout UniformesFinal) {
        guard uf.fl3.x > 0.5, let c = cmdF.makeComputeCommandEncoder() else { return }
        c.setComputePipelineState(calcChaud)
        c.setBytes(&uf, length: MemoryLayout<UniformesFinal>.stride, index: 0)
        c.setBuffer(chaud, offset: 0, index: 1)
        c.dispatchThreadgroups(MTLSize(width: 8, height: 8, depth: 1), threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
        c.setComputePipelineState(calcChaudTotal)
        c.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 1, height: 1, depth: 1))
        c.endEncoding()
    }

    // ce que lit la passe finale (sauf le texte, index 1)
    private func lierFinale(_ enc: MTLRenderCommandEncoder, _ uf: inout UniformesFinal, avecNebuleuses: Bool) {
        enc.setFragmentTexture(hdr, index: 0)
        enc.setFragmentTexture(avecNebuleuses ? (neb ?? noir) : noir, index: 2)
        enc.setFragmentTexture(voieLactee ?? noir, index: 3)
        enc.setFragmentTexture(halpha ?? textureVide, index: 4)
        enc.setFragmentTexture(centre?.texture ?? textureVide, index: 5)
        enc.setFragmentBytes(&uf, length: MemoryLayout<UniformesFinal>.stride, index: 0)
        enc.setFragmentBuffer(acc, offset: 0, index: 1)
        enc.setFragmentBuffer(chaud, offset: 0, index: 2)
    }

    // ---------------------------------------------------------------- 0.20 : tournage (Tournage.swift)
    // Chaque image de la vidéo est la moyenne de N sous-images : instants répartis sur la pose (flou de bougé de tout,
    // reflets d'objectif compris : chaque sous-image a sa traînée d'étoiles, exactement la part de pose qui lui revient),
    // décalages du pixel (lissage de la lentille d'un trou noir), bruit des nébuleuses renouvelé. Les deux parts de la
    // lumière (A avant le gamma, B après) sont moyennées en flottants 32 bits ; developper fait ensuite ce que fait la
    // passe finale à l'écran, pose le bandeau et écrit les valeurs pour la vidéo.
    private var pipeFinalHors: MTLRenderPipelineState?
    private var calcCumuler, calcDevelopper: MTLComputePipelineState?
    private var horsA, horsB: MTLTexture?, cumulA, cumulB: MTLBuffer?
    private var dernierUF: UniformesFinal?

    // caméra telle que le rendu l'emploie à cet instant (vibration près d'un trou noir actif comprise)
    func cameraVue(_ c: Camera, temps: Double) -> Camera { secouer(c, temps) }

    func remplacerVoyage(_ v: Voyage) {
        v.modelees = voyage.modelees
        voyage = v
        camPrec = nil; dernierTrou = -1
    }

    // Programmes du tournage, et liste des taches agrandie (tout le catalogue est lu : 8 millions de taches, 128 Mo)
    func preparerTournage() throws {
        if pipeFinalHors != nil { return }
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = bib.makeFunction(name: "vsEcran")
        d.fragmentFunction = bib.makeFunction(name: "fsFinalHors")
        d.colorAttachments[0].pixelFormat = .rgba32Float
        d.colorAttachments[1].pixelFormat = .rgba32Float
        pipeFinalHors = try device.makeRenderPipelineState(descriptor: d)
        guard let fc = bib.makeFunction(name: "cumuler"), let fd = bib.makeFunction(name: "developper") else {
            throw Erreur.donnees("fonctions du tournage absentes de GaiaVoyage.metal")
        }
        calcCumuler = try device.makeComputePipelineState(function: fc)
        calcDevelopper = try device.makeComputePipelineState(function: fd)
        let ct = 8_000_000
        if capaciteTaches < ct, let b = device.makeBuffer(length: ct * 16, options: .storageModePrivate) {
            brillantes = b; capaciteTaches = ct
        }
        partBrillante = 0.15
    }

    // Résultat d'une sous-image : la caméra employée (avec sa vibration près d'un trou noir actif), et deux repères
    // à l'écran (px) pour régler le nombre de sous-images de l'image suivante : reflet d'objectif, trou noir
    struct SousImage { var cam: Camera; var reflet: SIMD2<Double>?; var trou: SIMD2<Double>?; var focale: Double }

    // Une sous-image : camera brute à cet instant ; av : celle de la sous-image d'avant (nil : départ, pas de traînée)
    func sousImage(camera brute: Camera, av: Camera?, temps: Double, W: Int, H: Int, hors: HorsLigne, poids: Float,
                   premiere: Bool) -> SousImage? {
        let cam = secouer(brute, temps)
        guard let p = preparer(cam: cam, av: av ?? cam, temps: temps, maintenant: temps, W: W, H: H, hors: hors),
              let pipe = pipeFinalHors, let calc = calcCumuler else { return nil }
        if horsA == nil || horsA!.width != W || horsA!.height != H || cumulA == nil {
            horsA = nil; horsB = nil; cumulA = nil; cumulB = nil
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba32Float, width: W, height: H, mipmapped: false)
            d.usage = [.renderTarget, .shaderRead]; d.storageMode = .private
            horsA = device.makeTexture(descriptor: d); horsB = device.makeTexture(descriptor: d)
            cumulA = device.makeBuffer(length: W * H * 16, options: .storageModePrivate)
            cumulB = device.makeBuffer(length: W * H * 16, options: .storageModePrivate)
        }
        guard let ta = horsA, let tb = horsB, let ca = cumulA, let cb = cumulB, let cmdF = file.makeCommandBuffer() else { return nil }
        var uf = p.uf
        pointChaud(cmdF, &uf)
        let rp = MTLRenderPassDescriptor()
        for (k, t) in [ta, tb].enumerated() {
            rp.colorAttachments[k].texture = t
            rp.colorAttachments[k].loadAction = .dontCare
            rp.colorAttachments[k].storeAction = .store
        }
        if let enc = cmdF.makeRenderCommandEncoder(descriptor: rp) {
            enc.setRenderPipelineState(pipe)
            lierFinale(enc, &uf, avecNebuleuses: p.avecNebuleuses)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            enc.endEncoding()
        }
        if let c = cmdF.makeComputeCommandEncoder() {
            var pc = SIMD4<Float>(poids, premiere ? 1 : 0, 0, 0)
            c.setComputePipelineState(calc)
            c.setTexture(ta, index: 0); c.setTexture(tb, index: 1)
            c.setBuffer(ca, offset: 0, index: 0); c.setBuffer(cb, offset: 0, index: 1)
            c.setBytes(&pc, length: 16, index: 2)
            c.dispatchThreads(MTLSize(width: W, height: H, depth: 1), threadsPerThreadgroup: MTLSize(width: 16, height: 16, depth: 1))
            c.endEncoding()
        }
        cmdF.commit()
        dernierUF = uf
        // repères : reflet d'objectif de l'étoile principale ; trou noir (repère caméra, en rayons -> écran)
        let o = p.objet
        let reflet: SIMD2<Double>? = o.fl[0].z > 0 ? SIMD2(Double(o.fl[0].x), Double(o.fl[0].y)) : nil
        var trou: SIMD2<Double>? = nil
        if o.tn[0].w > 0.5 && o.tn[0].z > 0 {
            let P = o.tn[0]
            trou = SIMD2(Double(W) / 2 + p.focale * Double(P.x / P.z), Double(H) / 2 - p.focale * Double(P.y / P.z))
        }
        return SousImage(cam: cam, reflet: reflet, trou: trou, focale: p.focale)
    }

    // Fin d'une image de la vidéo : moyenne des sous-images -> valeurs (sortie : 0 BGRA 8 bits, 1 RGBA 16 bits
    // petit-boutiste, 2 ARGB 16 bits gros-boutiste), bandeau posé à y (px du haut). Attend la fin du calcul.
    func developper(W: Int, H: Int, numero: UInt32, format: Int, sortie: MTLBuffer, bandeau: MTLTexture?, yBandeau: Int) {
        guard let calc = calcDevelopper, let ca = cumulA, let cb = cumulB, let uf = dernierUF,
              let cmd = file.makeCommandBuffer(), let c = cmd.makeComputeCommandEncoder() else { return }
        struct ParamDev { var p0, texte, p1: SIMD4<Float> }
        var pd = ParamDev(p0: SIMD4<Float>(Float(W), Float(H), uf.p1.x, Float(numero % 65536)),
                          texte: uf.texte,
                          p1: SIMD4<Float>(uf.p0.y, Float(yBandeau), Float(bandeau?.height ?? 0), Float(format)))
        c.setComputePipelineState(calc)
        c.setBuffer(ca, offset: 0, index: 0); c.setBuffer(cb, offset: 0, index: 1)
        c.setBytes(&pd, length: MemoryLayout<ParamDev>.stride, index: 2)
        c.setBuffer(sortie, offset: 0, index: 3); c.setBuffer(sortie, offset: 0, index: 4)
        c.setTexture(texte.texture ?? textureVide, index: 0)
        c.setTexture(bandeau ?? textureVide, index: 1)
        c.dispatchThreads(MTLSize(width: W, height: H, depth: 1), threadsPerThreadgroup: MTLSize(width: 16, height: 16, depth: 1))
        c.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
    }

    // Compteurs de la dernière image (pour le journal du tournage) : taches dessinées, capacité de la liste
    func taches() -> (Int, Int) { verrou.lock(); defer { verrou.unlock() }; return (nTaches, capaciteTaches) }
}
