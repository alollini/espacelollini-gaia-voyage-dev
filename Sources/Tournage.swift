// GaiaVoyage 0.20 — tournage de rushes vidéo pour Final Cut Pro (demande d'Alex).
//
// Déclenché par videos.txt, posé dans le dossier de GaiaVoyage (à côté de reglages.txt) : l'app calcule les vidéos
// de la liste au lieu de s'afficher en plein écran. En-tête : les groupes (taille et dossier de destination : par
// exemple 1920 × 1080 horizontal et 1080 × 1920 vertical) ; en bas : les parcours (un fichier par parcours et par
// groupe).
// Modèle commenté : videos_modele.txt.
//
// Vidéo calculée, pas filmée : temps exact (60 images/s par défaut), chaque image est la moyenne de N sous-images
// (au moins sous_images, davantage quand l'image bouge vite : un écart de 2 px au plus entre deux sous-images) :
// flou de bougé de tout (reflets d'objectif compris), lissage de la lentille des trous noirs, bruit des nébuleuses
// moyenné. Tout le catalogue est lu à chaque image (aucun budget), au niveau de qualité le plus haut. ProRes 422
// (.mov ; 0.20, demande d'Alex : 422 par défaut au lieu de 422 HQ, un tiers de place en moins), couleurs Rec. 709 (mêmes primaires que le sRGB de l'écran ; valeurs telles quelles). Bandeau et texte :
// ceux de l'économiseur (logo, GAIA DR4, by EspaceLollini.com ; nom et distance qui reste).
// Reprise : une vidéo déjà faite n'est pas refaite (le fichier existe) ; une vidéo interrompue (.partiel.mov) est
// refaite. Journal : videos_journal.txt, à côté de videos.txt.
import AppKit
import AVFoundation
import CoreVideo
import Metal
import simd

// ---------------------------------------------------------------- le plan (videos.txt)
struct GroupeVideo {
    var nom: String
    var largeur, hauteur: Int
    var dossier: URL
    var champ: Double            // champ horizontal (degrés)
    var marge: Double            // part de la hauteur laissée sous le bandeau (Shorts : boutons de YouTube)
}

enum Mouvement {
    case arrivee(dest: Int, longueurAL: Double, puis: Double)
    case orbite(dest: Int, duree: Double, vitesse: Double)
    case voyage(de: Int, vers: Int, frole: Int?, distanceAL: Double, passageAL: Double?, puis: Double)
}

struct Parcours { var nom: String; var mouvement: Mouvement; var graine: UInt64 }

struct PlanTournage {
    var groupes: [GroupeVideo] = []
    var parcours: [Parcours] = []
    var sousImages = 8
    var obturateur = 1.0
    var imagesParSeconde = 60
    var codec = AVVideoCodecType.proRes422
    var codecNom = "ProRes 422"
    var octetsParPixel = 0.295          // ProRes 422 : environ 2,4 bits par pixel et par image (Apple ; HQ : 3,5)
    var essai = false
    var erreurs: [String] = []

    // nom sans accents ni majuscules, espaces simplifiés (pour reconnaître les destinations et les mots)
    static func plier(_ s: String) -> String {
        s.folding(options: [.caseInsensitive, .diacriticInsensitive], locale: Locale(identifier: "fr_FR"))
            .replacingOccurrences(of: "’", with: "'")
            .split(whereSeparator: { $0 == " " || $0 == "\t" }).joined(separator: " ")
    }

    static func nombre(_ s: String) -> Double? {
        Double(s.trimmingCharacters(in: .whitespaces).replacingOccurrences(of: ",", with: ".")
                .replacingOccurrences(of: " ", with: ""))
    }

    // premier nombre d'un texte (« 50 AL », « puis 8 s », « 3 °/s »)
    static func premierNombre(_ s: String) -> Double? {
        guard let r = s.range(of: "[0-9]+([.,][0-9]+)?", options: .regularExpression) else { return nil }
        return nombre(String(s[r]))
    }

    // FNV-1a : graine tirée du nom du parcours (le même nom refait le même arc)
    static func graine(_ s: String) -> UInt64 {
        var h: UInt64 = 0xcbf29ce484222325
        for b in s.utf8 { h = (h ^ UInt64(b)) &* 0x100000001b3 }
        return h
    }

    static func lire(_ url: URL, destinations: [Destination], champ: Double) -> PlanTournage {
        var p = PlanTournage()
        guard let texte = try? String(contentsOf: url, encoding: .utf8) else {
            p.erreurs.append("videos.txt illisible (texte UTF-8 attendu)"); return p
        }
        let noms = destinations.map { plier($0.nom) }
        func trouver(_ nom: String) -> Int? {
            let n = plier(nom.trimmingCharacters(in: .whitespaces))
            if let i = noms.firstIndex(of: n) { return i }
            let l = noms.indices.filter { noms[$0].contains(n) }
            return l.count == 1 ? l[0] : nil
        }
        var enParcours = false
        for (k, brute) in texte.components(separatedBy: .newlines).enumerated() {
            var ligne = brute
            if let r = ligne.range(of: "(^|[ \t])#", options: .regularExpression) { ligne = String(ligne[..<r.lowerBound]) }
            ligne = ligne.trimmingCharacters(in: .whitespaces)
            if ligne.isEmpty { continue }
            let plie = plier(ligne)
            if plie.hasPrefix("[") { enParcours = plie.hasPrefix("[parcours"); continue }
            guard let eg = ligne.firstIndex(of: "=") else {
                p.erreurs.append("ligne \(k + 1) : « = » attendu"); continue
            }
            let cle = ligne[..<eg].trimmingCharacters(in: .whitespaces)
            let valeur = ligne[ligne.index(after: eg)...].trimmingCharacters(in: .whitespaces)
            let parts = valeur.split(separator: ";").map { $0.trimmingCharacters(in: .whitespaces) }
            if !enParcours {
                switch plier(cle) {
                case "sous_images":
                    p.sousImages = min(max(Int(nombre(valeur) ?? 8), 1), 128)
                case "obturateur":
                    p.obturateur = min(max(nombre(valeur) ?? 1, 0.05), 1)
                case "images_par_seconde":
                    p.imagesParSeconde = min(max(Int(nombre(valeur) ?? 60), 12), 120)
                case "essai":
                    p.essai = (nombre(valeur) ?? 0) > 0
                case "prores":
                    switch plier(valeur).replacingOccurrences(of: " ", with: "") {
                    case "hq", "422hq": p.codec = .proRes422HQ; p.codecNom = "ProRes 422 HQ"; p.octetsParPixel = 0.4425
                    case "lt", "422lt": p.codec = .proRes422LT; p.codecNom = "ProRes 422 LT"; p.octetsParPixel = 0.205
                    case "4444": p.codec = .proRes4444; p.codecNom = "ProRes 4444"; p.octetsParPixel = 0.66
                    default: p.codec = .proRes422; p.codecNom = "ProRes 422"; p.octetsParPixel = 0.295
                    }
                default:
                    // groupe : « nom = largeur x hauteur ; dossier [; champ 40] [; marge 20] »
                    let dims = parts.first.map { plier($0).replacingOccurrences(of: "×", with: "x")
                        .split(separator: "x").map { String($0) } } ?? []
                    guard parts.count >= 2, dims.count == 2, let l = nombre(dims[0]), let h = nombre(dims[1]) else {
                        p.erreurs.append("ligne \(k + 1) : « \(cle) » inconnu (groupe : largeur x hauteur ; dossier)")
                        continue
                    }
                    let W = Int(l), H = Int(h)
                    guard W >= 16, H >= 16, W <= 8192, H <= 8192, W % 2 == 0, H % 2 == 0 else {
                        p.erreurs.append("ligne \(k + 1) : taille \(W) x \(H) refusée (nombres pairs, 16 à 8192)"); continue
                    }
                    let chemin = (parts[1] as NSString).expandingTildeInPath
                    guard chemin.hasPrefix("/") else {
                        p.erreurs.append("ligne \(k + 1) : dossier à donner en entier (/Volumes/…)"); continue
                    }
                    var g = GroupeVideo(nom: cle, largeur: W, hauteur: H, dossier: URL(fileURLWithPath: chemin),
                                        champ: H > W ? 40 : champ, marge: H > W ? 0.25 : 0)
                    for o in parts.dropFirst(2) {
                        let x = plier(o)
                        if x.hasPrefix("champ"), let v = premierNombre(x) { g.champ = min(max(v, 10), 120) }
                        if x.hasPrefix("marge"), let v = premierNombre(x) { g.marge = min(max(v, 0), 60) / 100 }
                    }
                    p.groupes.append(g)
                }
                continue
            }
            // parcours : « nom du fichier = mouvement destination ; options »
            let nom = cle.replacingOccurrences(of: "/", with: "-").replacingOccurrences(of: ":", with: "-")
            guard let tete = parts.first, !nom.isEmpty else { continue }
            let mots = tete.split(separator: " ", maxSplits: 1).map { String($0) }
            guard mots.count == 2 else { p.erreurs.append("ligne \(k + 1) : mouvement et destination attendus"); continue }
            let options = parts.dropFirst().map { plier($0) }
            func option(_ debut: String) -> Double? {
                options.first(where: { $0.hasPrefix(debut) }).flatMap { premierNombre($0) }
            }
            let puis = option("puis")
            switch plier(mots[0]) {
            case "arrivee":
                guard let i = trouver(mots[1]) else { p.erreurs.append("ligne \(k + 1) : destination « \(mots[1]) » introuvable"); continue }
                let L = options.first(where: { $0.hasSuffix(" al") && !$0.hasPrefix("puis") }).flatMap { premierNombre($0) } ?? 50
                p.parcours.append(Parcours(nom: nom, mouvement: .arrivee(dest: i, longueurAL: max(L, 0.5), puis: puis ?? 8),
                                           graine: graine(nom)))
            case "orbite":
                guard let i = trouver(mots[1]) else { p.erreurs.append("ligne \(k + 1) : destination « \(mots[1]) » introuvable"); continue }
                let d = options.first(where: { $0.hasSuffix(" s") && !$0.contains("/") }).flatMap { premierNombre($0) } ?? 30
                let v = options.first(where: { $0.contains("/s") }).flatMap { premierNombre($0) } ?? 2
                p.parcours.append(Parcours(nom: nom, mouvement: .orbite(dest: i, duree: max(d, 1), vitesse: min(v, 30)),
                                           graine: graine(nom)))
            case "voyage":
                let ab = mots[1].replacingOccurrences(of: "→", with: "->").components(separatedBy: "->")
                guard ab.count == 2, let a = trouver(ab[0]), let b = trouver(ab[1]), a != b else {
                    p.erreurs.append("ligne \(k + 1) : voyage : « départ -> arrivée » (deux destinations connues)"); continue
                }
                var frole: Int? = nil, dist = 1.0
                if let o = parts.dropFirst().first(where: { plier($0).hasPrefix("frole") }) {
                    // « frôle Antarès à 1 AL »
                    var reste = String(o.drop(while: { $0 != " " })).trimmingCharacters(in: .whitespaces)
                    if let r = reste.range(of: "[ \t]+(à|a)[ \t]+[0-9]", options: [.regularExpression, .backwards]) {
                        dist = premierNombre(String(reste[r.lowerBound...])) ?? 1
                        reste = String(reste[..<r.lowerBound])
                    }
                    guard let f = trouver(reste), destinations[f].type == "etoile" else {
                        p.erreurs.append("ligne \(k + 1) : étoile à frôler « \(reste) » introuvable"); continue
                    }
                    frole = f
                }
                let passage = options.first(where: { $0.hasPrefix("passage") }).flatMap { premierNombre($0) }
                p.parcours.append(Parcours(nom: nom, mouvement: .voyage(de: a, vers: b, frole: frole, distanceAL: max(dist, 0.001),
                                                                        passageAL: passage, puis: puis ?? 6),
                                           graine: graine(nom)))
            default:
                p.erreurs.append("ligne \(k + 1) : mouvement « \(mots[0]) » inconnu (arrivée, orbite, voyage)")
            }
        }
        if p.groupes.isEmpty { p.erreurs.append("aucun groupe de vidéos dans l'en-tête (taille et dossier)") }
        if p.essai {                                     // brouillon : quart de définition, une sous-image
            p.groupes = p.groupes.map { g in
                var e = g
                e.largeur = max(g.largeur / 4 / 2 * 2, 16); e.hauteur = max(g.hauteur / 4 / 2 * 2, 16)
                return e
            }
        }
        return p
    }

    // fichier de la vidéo d'un parcours dans un groupe
    func fichier(_ p: Parcours, _ g: GroupeVideo) -> URL {
        g.dossier.appendingPathComponent(p.nom + (essai ? " essai" : "") + ".mov")
    }
    func aFaire() -> [(Parcours, GroupeVideo)] {
        var l: [(Parcours, GroupeVideo)] = []
        for p in parcours { for g in groupes where !FileManager.default.fileExists(atPath: fichier(p, g).path) { l.append((p, g)) } }
        return l
    }
}

// ---------------------------------------------------------------- écriture ProRes
private enum ErreurTournage: Error, CustomStringConvertible {
    case message(String)
    var description: String { switch self { case .message(let m): return m } }
}

private final class EcrivainVideo {
    let writer: AVAssetWriter
    let entree: AVAssetWriterInput
    let adaptateur: AVAssetWriterInputPixelBufferAdaptor
    let fps: Int32

    init(url: URL, W: Int, H: Int, codec: AVVideoCodecType, format: OSType, fps: Int) throws {
        try? FileManager.default.removeItem(at: url)
        writer = try AVAssetWriter(outputURL: url, fileType: .mov)
        let couleurs: [String: Any] = [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
                                       AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
                                       AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]
        let reglages: [String: Any] = [AVVideoCodecKey: codec, AVVideoWidthKey: W, AVVideoHeightKey: H,
                                       AVVideoColorPropertiesKey: couleurs]
        entree = AVAssetWriterInput(mediaType: .video, outputSettings: reglages)
        entree.expectsMediaDataInRealTime = false
        adaptateur = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: entree, sourcePixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: format,
            kCVPixelBufferWidthKey as String: W, kCVPixelBufferHeightKey as String: H])
        self.fps = Int32(fps)
        guard writer.canAdd(entree) else { throw ErreurTournage.message("AVAssetWriter refuse cette vidéo (\(W) x \(H))") }
        writer.add(entree)
        guard writer.startWriting() else {
            throw ErreurTournage.message("écriture impossible : \(writer.error?.localizedDescription ?? "?")")
        }
        writer.startSession(atSourceTime: .zero)
    }

    // remplir(adresse, octets par ligne) écrit l'image dans le tampon de la vidéo
    func ajouter(image f: Int, _ remplir: (UnsafeMutableRawPointer, Int) -> Void) throws {
        while !entree.isReadyForMoreMediaData {
            if writer.status == .failed { throw ErreurTournage.message("écriture : \(writer.error?.localizedDescription ?? "?")") }
            usleep(2000)
        }
        guard let pool = adaptateur.pixelBufferPool else { throw ErreurTournage.message("tampons vidéo indisponibles") }
        var pb: CVPixelBuffer?
        CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pb)
        guard let b = pb else { throw ErreurTournage.message("tampon vidéo impossible") }
        CVPixelBufferLockBaseAddress(b, [])
        if let base = CVPixelBufferGetBaseAddress(b) { remplir(base, CVPixelBufferGetBytesPerRow(b)) }
        CVPixelBufferUnlockBaseAddress(b, [])
        CVBufferSetAttachment(b, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2, .shouldPropagate)
        CVBufferSetAttachment(b, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2, .shouldPropagate)
        CVBufferSetAttachment(b, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, .shouldPropagate)
        guard adaptateur.append(b, withPresentationTime: CMTime(value: CMTimeValue(f), timescale: fps)) else {
            throw ErreurTournage.message("image \(f) refusée : \(writer.error?.localizedDescription ?? "?")")
        }
    }

    func finir() throws {
        entree.markAsFinished()
        let s = DispatchSemaphore(value: 0)
        writer.finishWriting { s.signal() }
        s.wait()
        guard writer.status == .completed else {
            throw ErreurTournage.message("fin d'écriture : \(writer.error?.localizedDescription ?? "?")")
        }
    }
}

// ---------------------------------------------------------------- le tournage
final class Tournage {
    let plan: PlanTournage
    let rendu: Rendu
    let ressources: Ressources
    let journal: URL?
    var arret = false                                   // fenêtre fermée : on s'arrête à la fin de l'image
    private var bandeaux: [String: MTLTexture] = [:]    // un par groupe (préparés par AppKit, sur le fil principal)
    // sortie des valeurs : 0 = BGRA 8 bits ; 1 = RGBA 16 bits petit-boutiste (par défaut : les 10 bits de ProRes sont
    // gardés, tramage d'un niveau de 10 bits ; acceptés par AVFoundation, essai-mac du 15 déc.) ; 2 = ARGB 16 bits
    var formatSortie = 1
    private static let formats: [OSType] = [kCVPixelFormatType_32BGRA, 0x6C363472 /* 'l64r' */, 0x62363461 /* 'b64a' */]

    init(fichier: URL, rendu: Rendu, ressources: Ressources) {
        self.rendu = rendu; self.ressources = ressources
        plan = PlanTournage.lire(fichier, destinations: rendu.voyage.dest, champ: rendu.reglages.champ)
        journal = ressources.dossier?.appendingPathComponent("videos_journal.txt")
    }

    // À appeler sur le fil principal (AppKit) avant executer
    func preparerBandeaux() {
        guard rendu.reglages.bandeau > 0 else { return }
        for g in plan.groupes where bandeaux[g.nom] == nil {
            bandeaux[g.nom] = Tournage.bandeau(ressources, W: g.largeur, H: g.hauteur,
                                               version: rendu.reglages.bandeau >= 2 ? 2 : 1, device: rendu.device)
        }
    }

    // Le bandeau de l'économiseur (logo de l'ESA, GAIA DR4, by EspaceLollini.com), dessiné par AppKit dans une image
    // sRGB prémultipliée, comme à l'écran (tailles selon la hauteur de la vidéo)
    static func bandeau(_ res: Ressources, W: Int, H: Int, version: Int, device: MTLDevice) -> MTLTexture? {
        let E = CGFloat(H), hB = Int((0.11 * E).rounded(.up))
        let b = Bandeau(ressources: res)
        b.frame = NSRect(x: 0, y: 0, width: CGFloat(W), height: CGFloat(hB))
        b.hauteurEcran = E
        b.version = version
        guard let srgb = CGColorSpace(name: CGColorSpace.sRGB),
              let ctx = CGContext(data: nil, width: W, height: hB, bitsPerComponent: 8, bytesPerRow: W * 4, space: srgb,
                                  bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
        b.draw(b.bounds)
        NSGraphicsContext.restoreGraphicsState()
        guard let data = ctx.data else { return nil }
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: W, height: hB, mipmapped: false)
        d.usage = .shaderRead
        guard let t = device.makeTexture(descriptor: d) else { return nil }
        t.replace(region: MTLRegionMake2D(0, 0, W, hB), mipmapLevel: 0, withBytes: data, bytesPerRow: W * 4)
        return t
    }

    private func noter(_ l: String) {
        guard let u = journal else { return }
        let df = DateFormatter(); df.dateFormat = "yyyy-MM-dd HH:mm:ss"
        let ligne = df.string(from: Date()) + "  " + l + "\n"
        if !FileManager.default.fileExists(atPath: u.path) { FileManager.default.createFile(atPath: u.path, contents: nil) }
        if let h = try? FileHandle(forWritingTo: u) { h.seekToEndOfFile(); h.write(ligne.data(using: .utf8)!); h.closeFile() }
    }

    static func duree(_ s: Double) -> String {
        let m = Int((s / 60).rounded())
        return m >= 60 ? "\(m / 60) h \(String(format: "%02d", m % 60))" : (m >= 1 ? "\(m) min" : "\(Int(s.rounded())) s")
    }

    private func lancer(_ m: Mouvement, _ v: Voyage, graine: UInt64) -> Double? {
        switch m {
        case .arrivee(let i, let L, let puis): v.tournerArrivee(i, longueurAL: L, puis: puis, graine: graine); return nil
        case .orbite(let i, let d, let vit): v.tournerOrbite(i, duree: d, vitesse: vit, graine: graine); return nil
        case .voyage(let a, let b, let f, let dAL, let pAL, let puis):
            // passage près de l'étoile : 0,5 × sa distance par seconde (elle balaie l'image en 2 à 3 s), sauf réglage
            let vp = (pAL ?? 0.5 * dAL) * PC_PAR_AL
            return v.tournerVoyage(de: a, vers: b, frole: f, distance: dAL * PC_PAR_AL, vitesse: vp, puis: puis, graine: graine)
        }
    }

    // nombre d'images d'un parcours (simulation seule, pas de 1/240 s) ; distance à l'étoile frôlée (pc)
    private func compter(_ p: Parcours) -> (Int, Double?) {
        let v = Voyage(destinations: rendu.voyage.dest, reglages: rendu.reglages)
        let d = lancer(p.mouvement, v, graine: p.graine)
        var t = 0.0
        while !v.fini && t < 1200 { v.avance(1.0 / 240); t += 1.0 / 240 }
        return (Int((t * Double(plan.imagesParSeconde)).rounded(.up)) + 1, d)
    }

    // Vérification sans calcul d'image : le plan tel qu'il est lu, et la durée de chaque parcours
    func resume() -> [String] {
        var l = plan.erreurs.map { "ERREUR " + $0 }
        for g in plan.groupes {
            l.append("groupe \(g.nom) : \(g.largeur) x \(g.hauteur), champ \(g.champ)°, marge \(Int((g.marge * 100).rounded())) %, \(g.dossier.path)")
        }
        for p in plan.parcours {
            let (n, d) = compter(p)
            var x = "parcours « \(p.nom) » : \(n) images (" + String(format: "%.1f", Double(n) / Double(plan.imagesParSeconde)) + " s)"
            if let d = d { x += ", étoile frôlée à " + String(format: "%.3f", d / PC_PAR_AL) + " AL" }
            l.append(x)
        }
        return l
    }

    // Tout le tournage. progres : une ligne d'état (souvent) ; apercu : l'image en cours (toutes les 3 s)
    func executer(progres: @escaping (String) -> Void, apercu: @escaping (CGImage) -> Void) -> Bool {
        for e in plan.erreurs { noter("ERREUR " + e) }
        let travail = plan.aFaire()
        noter("Tournage : \(plan.parcours.count) parcours, \(plan.groupes.count) groupes, \(travail.count) vidéos à faire ; "
              + "\(plan.codecNom), \(plan.imagesParSeconde) i/s, \(plan.essai ? "ESSAI (quart de définition, 1 sous-image)" : "\(plan.sousImages) sous-images au moins")")
        guard !travail.isEmpty else { progres("Rien à faire : toutes les vidéos de videos.txt existent déjà."); return true }
        do { try rendu.preparerTournage() } catch {
            noter("ERREUR \(error)"); progres("Tournage impossible : \(error)"); return false
        }
        // durées, pour l'estimation du temps restant (proportionnelle aux pixels × images)
        let images = travail.map { compter($0.0).0 }
        var charge = zip(travail, images).map { Double($0.0.1.largeur * $0.0.1.hauteur) * Double($0.1) }
        var secondesParCharge: Double? = nil
        var ok = true
        for (k, (p, g)) in travail.enumerated() {
            if arret { break }
            let debut = Date()
            do {
                // temps restant de tout le tournage : proportionnel aux pixels × images (mesuré sur les vidéos faites,
                // ou sur celle en cours au début)
                let r = try filmer(p, g, numero: k, total: travail.count, prevues: images[k], progres: progres, apercu: apercu,
                                   reste: { fait, parPixel in
                                       (secondesParCharge ?? parPixel) * (charge[k...].reduce(0, +) - fait * charge[k])
                                   })
                let secondes = Date().timeIntervalSince(debut)
                if charge[k] > 0 { secondesParCharge = secondes / charge[k] }
                charge[k] = 0
                noter("OK \(p.nom) [\(g.nom) \(g.largeur) x \(g.hauteur)] : " + r + ", calcul " + Tournage.duree(secondes))
            } catch {
                ok = false
                noter("ERREUR \(p.nom) [\(g.nom)] : \(error)")
                progres("Erreur pour \(p.nom) (\(g.nom)) : \(error)")
                if let e = error as? ErreurTournage, e.description.hasPrefix("disque") { break }   // inutile d'insister
            }
        }
        noter(arret ? "Tournage interrompu." : "Tournage terminé.")
        return ok && !arret
    }

    // R2 (suite à faible écart) : décalages du pixel bien répartis, d'une sous-image à l'autre
    private static func gigue(_ n: UInt32) -> SIMD2<Float> {
        let a1 = 0.7548776662466927, a2 = 0.5698402909980532
        let x = (0.5 + a1 * Double(n)).truncatingRemainder(dividingBy: 1), y = (0.5 + a2 * Double(n)).truncatingRemainder(dividingBy: 1)
        return SIMD2<Float>(Float(x - 0.5), Float(y - 0.5))
    }

    private static func angle(_ a: SIMD3<Double>, _ b: SIMD3<Double>) -> Double { acos(min(max(dot(a, b), -1), 1)) }

    private func filmer(_ p: Parcours, _ g: GroupeVideo, numero: Int, total: Int, prevues: Int,
                        progres: (String) -> Void, apercu: (CGImage) -> Void, reste: (Double, Double) -> Double) throws -> String {
        let W = g.largeur, H = g.hauteur, fps = plan.imagesParSeconde
        // dossier : un disque externe doit être branché (sinon on écrirait dans /Volumes sur le disque interne)
        let comps = g.dossier.pathComponents
        if comps.count >= 3 && comps[1] == "Volumes" && !FileManager.default.fileExists(atPath: "/Volumes/" + comps[2]) {
            throw ErreurTournage.message("disque « \(comps[2]) » absent : le brancher, puis relancer")
        }
        try FileManager.default.createDirectory(at: g.dossier, withIntermediateDirectories: true)
        let fichierFinal = plan.fichier(p, g)
        let partiel = fichierFinal.deletingPathExtension().appendingPathExtension("partiel.mov")
        // place sur le disque : estimation ProRes (au plus), 10 % de marge
        let besoin = plan.octetsParPixel * Double(W * H) * Double(prevues)
        if let v = try? g.dossier.resourceValues(forKeys: [.volumeAvailableCapacityKey]), let libre = v.volumeAvailableCapacity,
           Double(libre) < 1.1 * besoin {
            throw ErreurTournage.message("disque plein : \(Int(besoin / 1e9)) Go nécessaires, \(libre / 1_000_000_000) Go libres")
        }
        // voyage imposé, rendu
        let v = Voyage(destinations: rendu.voyage.dest, reglages: rendu.reglages)
        let distanceFrole = lancer(p.mouvement, v, graine: p.graine)
        rendu.remplacerVoyage(v)
        let bpp = formatSortie == 0 ? 4 : 8
        guard let sortie = rendu.device.makeBuffer(length: W * H * bpp, options: .storageModeShared) else {
            throw ErreurTournage.message("mémoire insuffisante pour \(W) x \(H)")
        }
        let ecrivain = try EcrivainVideo(url: partiel, W: W, H: H, codec: plan.codec, format: Tournage.formats[formatSortie], fps: fps)
        let margeBas = Float((g.marge * Double(H)).rounded())
        let ban = bandeaux[g.nom]
        let basTexte = margeBas + (ban != nil ? Float(0.055 * Double(H)) : 0)
        let yBandeau = H - Int(margeBas) - (ban?.height ?? 0)
        let sim = 128                                   // pas de la simulation : 1/128 d'image, quel que soit N
        let h = 1.0 / (Double(fps) * Double(sim))
        let nBase = plan.essai ? 1 : plan.sousImages
        var N = nBase, f = 0, n: UInt32 = 0
        var sommeN = 0, maxN = 0, avertissements: Set<String> = []
        var tApercu = Date.distantPast, tEtat = Date.distantPast
        var finPrecedente: Rendu.SousImage? = nil     // dernière sous-image de l'image d'avant (mouvement)
        let debut = Date()
        let maxImages = fps * 1200
        while !v.fini && f < maxImages {
            if arret { throw ErreurTournage.message("interrompu") }
            let tDebut = Double(f) / Double(fps)
            var camPrec: Camera? = v.saut ? nil : rendu.cameraVue(v.camera(), temps: tDebut)
            v.saut = false
            let sautImage = camPrec == nil
            var gi = 0
            var dernier: Rendu.SousImage? = nil
            for k in 0..<N {
                let gk = max(Int((Double(k + 1) * plan.obturateur * Double(sim) / Double(N)).rounded()), gi)
                while gi < gk { v.avance(h); gi += 1 }
                if v.saut { camPrec = nil; v.saut = false }
                let t = (Double(f) + Double(gi) / Double(sim)) / Double(fps)
                let hl = Rendu.HorsLigne(champ: g.champ, gigue: Tournage.gigue(n), sousImage: n, basTexte: basTexte, texte: true)
                guard let si = rendu.sousImage(camera: v.camera(), av: camPrec, temps: t, W: W, H: H, hors: hl,
                                               poids: 1 / Float(N), premiere: k == 0) else {
                    throw ErreurTournage.message("rendu impossible (mémoire du GPU ?)")
                }
                n &+= 1
                camPrec = si.cam
                dernier = si
            }
            while gi < sim { v.avance(h); gi += 1 }      // reste de l'intervalle (obturateur < 1)
            rendu.developper(W: W, H: H, numero: UInt32(f), format: formatSortie, sortie: sortie, bandeau: ban, yBandeau: yBandeau)
            let src = sortie.contents()
            try ecrivain.ajouter(image: f) { base, rangee in
                for y in 0..<H { memcpy(base + y * rangee, src + y * W * bpp, W * bpp) }
            }
            let (nt, cap) = rendu.taches()
            if nt > cap { avertissements.insert("liste des taches pleine (\(nt) > \(cap))") }
            sommeN += N; maxN = max(maxN, N)
            // sous-images de l'image suivante : selon ce qui a bougé d'une image à l'autre (2 px au plus entre deux
            // sous-images) : rotation de la caméra, reflet de l'étoile principale, trou noir
            if let a = finPrecedente, let b = dernier, !plan.essai, !sautImage {
                var d = max(Tournage.angle(a.cam.avant, b.cam.avant), Tournage.angle(a.cam.haut, b.cam.haut)) * b.focale
                if let r0 = a.reflet, let r1 = b.reflet { d = max(d, 2.4 * length(r1 - r0)) }
                if let t0 = a.trou, let t1 = b.trou { d = max(d, length(t1 - t0)) }
                var m = nBase
                while m < 128 && Double(m) < d / 2 { m *= 2 }
                N = m
            }
            finPrecedente = dernier
            f += 1
            let maintenant = Date()
            if maintenant.timeIntervalSince(tEtat) > 0.5 {
                tEtat = maintenant
                let parImage = maintenant.timeIntervalSince(debut) / Double(f)
                let fait = min(Double(f) / Double(max(prevues, 1)), 1)
                let resteVideo = Double(max(prevues - f, 0)) * parImage
                let tout = " ; tout : ~" + Tournage.duree(reste(fait, parImage / Double(W * H)))
                progres("Vidéo \(numero + 1)/\(total) : \(p.nom) — \(g.nom) \(W) x \(H)\n"
                        + "image \(f) sur ~\(prevues) (\(Int(100 * fait)) %) ; \(N) sous-images ; "
                        + String(format: "%.1f", parImage) + " s par image ; reste ~" + Tournage.duree(resteVideo) + tout)
            }
            if maintenant.timeIntervalSince(tApercu) > 3, let im = Tournage.image(sortie, W: W, H: H, format: formatSortie) {
                tApercu = maintenant
                apercu(im)
            }
        }
        try ecrivain.finir()
        try? FileManager.default.removeItem(at: fichierFinal)
        try FileManager.default.moveItem(at: partiel, to: fichierFinal)
        let taille = ((try? FileManager.default.attributesOfItem(atPath: fichierFinal.path)[.size]) as? NSNumber)?.doubleValue ?? 0
        var r = "\(f) images (" + String(format: "%.1f", Double(f) / Double(fps)) + " s), sous-images "
            + String(format: "%.1f", Double(sommeN) / Double(max(f, 1))) + " en moyenne, \(maxN) au plus, "
            + String(format: "%.2f", taille / 1e9) + " Go"
        if let d = distanceFrole { r += ", étoile frôlée à " + String(format: "%.3f", d / PC_PAR_AL) + " AL" }
        for a in avertissements { r += " ; ATTENTION " + a }
        return r
    }

    // aperçu réduit (960 px de large au plus) de l'image en cours
    static func image(_ b: MTLBuffer, W: Int, H: Int, format: Int) -> CGImage? {
        let pas = max((W + 959) / 960, 1), w = W / pas, h = H / pas
        guard w > 0, h > 0 else { return nil }
        var px = [UInt8](repeating: 255, count: w * h * 4)
        let p8 = b.contents().bindMemory(to: UInt8.self, capacity: b.length)
        for y in 0..<h {
            for x in 0..<w {
                let o = ((y * pas) * W + x * pas), d = (y * w + x) * 4
                if format == 0 {
                    px[d] = p8[o * 4 + 2]; px[d + 1] = p8[o * 4 + 1]; px[d + 2] = p8[o * 4]
                } else if format == 1 {                  // RGBA 16 bits petit-boutiste : octet fort = 2e
                    px[d] = p8[o * 8 + 1]; px[d + 1] = p8[o * 8 + 3]; px[d + 2] = p8[o * 8 + 5]
                } else {                                 // ARGB 16 bits gros-boutiste : octet fort = 1er
                    px[d] = p8[o * 8 + 2]; px[d + 1] = p8[o * 8 + 4]; px[d + 2] = p8[o * 8 + 6]
                }
            }
        }
        guard let srgb = CGColorSpace(name: CGColorSpace.sRGB), let fournisseur = CGDataProvider(data: Data(px) as CFData)
        else { return nil }
        return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4, space: srgb,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue), provider: fournisseur,
                       decode: nil, shouldInterpolate: true, intent: .defaultIntent)
    }
}

// ---------------------------------------------------------------- fenêtre de suivi (app)
final class FenetreTournage: NSObject, NSWindowDelegate {
    let fenetre: NSWindow
    private let vue = NSImageView()
    private let etat = NSTextField(wrappingLabelWithString: "Préparation…")
    private var tournage: Tournage?
    private var activite: NSObjectProtocol?

    init(tournage t: Tournage) {
        tournage = t
        fenetre = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1000, height: 680),
                           styleMask: [.titled, .closable, .miniaturizable], backing: .buffered, defer: false)
        super.init()
        fenetre.isReleasedWhenClosed = false
        fenetre.title = "GaiaVoyage — tournage des vidéos"
        fenetre.delegate = self
        let fond = NSView(frame: NSRect(x: 0, y: 0, width: 1000, height: 680))
        vue.frame = NSRect(x: 20, y: 120, width: 960, height: 540)
        vue.imageScaling = .scaleProportionallyUpOrDown
        vue.wantsLayer = true
        vue.layer?.backgroundColor = NSColor.black.cgColor
        etat.frame = NSRect(x: 20, y: 12, width: 960, height: 96)
        etat.font = NSFont.monospacedDigitSystemFont(ofSize: 13, weight: .regular)
        fond.addSubview(vue); fond.addSubview(etat)
        fenetre.contentView = fond
        fenetre.center()
    }

    func demarrer() {
        guard let t = tournage else { return }
        t.preparerBandeaux()
        // pas de mise en veille pendant le calcul (l'écran, lui, peut s'éteindre)
        activite = ProcessInfo.processInfo.beginActivity(options: [.idleSystemSleepDisabled, .userInitiated],
                                                          reason: "GaiaVoyage : tournage des vidéos")
        fenetre.makeKeyAndOrderFront(nil)
        let fil = Thread { [weak self] in
            let ok = t.executer(progres: { s in DispatchQueue.main.async { self?.etat.stringValue = s } },
                                apercu: { im in
                                    DispatchQueue.main.async { self?.vue.image = NSImage(cgImage: im, size: .zero) }
                                })
            DispatchQueue.main.async {
                guard let self = self else { return }
                if let a = self.activite { ProcessInfo.processInfo.endActivity(a) }
                self.etat.stringValue = (ok ? "Tournage terminé. " : "Tournage arrêté (voir videos_journal.txt). ")
                    + "Les vidéos sont dans les dossiers de videos.txt. Pour retrouver l'app habituelle : renommer ou "
                    + "retirer videos.txt, puis relancer. (Cmd-Q pour quitter.)"
                NSSound(named: "Glass")?.play()
            }
        }
        fil.stackSize = 8 << 20
        fil.start()
    }

    func windowWillClose(_ n: Notification) {
        tournage?.arret = true                       // la vidéo en cours reste en .partiel.mov : refaite au lancement suivant
        NSApp.terminate(nil)
    }
}
