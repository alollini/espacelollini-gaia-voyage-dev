// GaiaVoyage — bandeau du bas (plein écran) : logo de l'ESA, « GAIA DR4 » dans la police de l'ESA,
// « by EspaceLollini.com » en petite police système, suivi de « now showing 4.0M stars from 15.2M » (0.10 : dans la langue choisie) ; au bout de
// la même ligne, les mesures (app de test seulement, 0.8) et, au-dessus, l'aide des touches (0.9 : touches H ou ?).
// Dessiné par AppKit par-dessus l'image Metal : il reste net à la définition native de l'écran, même quand les
// étoiles sont calculées en 1 080 lignes puis agrandies. Redessiné une fois par seconde au plus : coût négligeable.
//
// r26 (demande d'Alex) : le logo de l'ESA et « GAIA DR4 » sont une image (Marque/logo1.png plein, logo2.png en lignes,
// faites par Outils/faire_logo.py à partir de la police de l'ESA, qui n'est plus livrée avec l'application).
// L'image fait LOGO_HAUT points de haut pour un logo de 0,034 E ; la ligne de base de son titre est à LOGO_BASE
// points du bas : « by EspaceLollini.com » s'écrit à la suite, sur cette ligne.
// r26 : les annonces (nom de la destination, distance) sont dessinées ici aussi (vue Annonces), à la définition de
// l'écran : elles étaient composées dans l'image calculée, donc floues quand elle est agrandie (540 lignes).
import AppKit
import CoreText

final class Bandeau: NSView {
    var hauteurEcran: CGFloat = 1080 { didSet { needsDisplay = true } }   // référence des tailles (points)
    var mesures = "" { didSet { if mesures != oldValue { needsDisplay = true } } }
    var etoiles = "" { didSet { if etoiles != oldValue { needsDisplay = true } } }
    var version = 1 { didSet { if version != oldValue { needsDisplay = true } } }   // 1 = logo plein, 2 = en lignes
    var aide: [(touche: String, quoi: String)] = [] { didSet { needsDisplay = true } }  // de haut en bas
    private var logos: [Int: NSImage] = [:]      // 1 : logo plein, 2 : logo en lignes (avec « GAIA DR4 »)
    static let logoHaut: CGFloat = 241, logoBase: CGFloat = 61.5     // donnés par Outils/faire_logo.py

    init(ressources: Ressources) {
        super.init(frame: .zero)
        wantsLayer = true
        for u in Bandeau.fichiers(ressources) {
            let n = u.lastPathComponent.lowercased()
            if n == "logo1.png" { logos[1] = NSImage(contentsOf: u) }
            if n == "logo2.png" { logos[2] = NSImage(contentsOf: u) }
        }
    }
    required init?(coder: NSCoder) { nil }

    override var isOpaque: Bool { false }
    override func hitTest(_ p: NSPoint) -> NSView? { nil }           // ne capte ni clic ni clavier

    // Dossier « Marque » : d'abord celui du projet (on y glisse ses fichiers), sinon la copie dans le paquet
    static func fichiers(_ r: Ressources) -> [URL] {
        var dossiers: [URL] = []
        if let d = r.dossier { dossiers.append(d.appendingPathComponent("Marque")) }
        if let d = r.paquet.resourceURL { dossiers.append(d.appendingPathComponent("Marque")) }
        for d in dossiers {
            if let l = try? FileManager.default.contentsOfDirectory(at: d, includingPropertiesForKeys: nil), !l.isEmpty {
                return l.sorted { $0.lastPathComponent < $1.lastPathComponent }
            }
        }
        return []
    }

    // Une ligne de texte CoreText (couleur en gris clair, espacement des lettres en points)
    private func ligne(_ s: String, _ f: CTFont, _ blanc: CGFloat, _ espace: CGFloat = 0) -> CTLine {
        let a: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): f,
            NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: blanc, alpha: 1),
            NSAttributedString.Key(kCTKernAttributeName as String): espace]
        return CTLineCreateWithAttributedString(NSAttributedString(string: s, attributes: a) as CFAttributedString)
    }

    private func largeur(_ l: CTLine) -> CGFloat { CGFloat(CTLineGetTypographicBounds(l, nil, nil, nil)) }

    override func draw(_ r: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        let E = hauteurEcran
        let marge = (0.022 * E).rounded(), hLogo = 0.034 * E, corpsTitre = 0.024 * E
        ctx.saveGState()
        defer { ctx.restoreGState() }
        ctx.textMatrix = .identity
        // halo sombre : lisible sur la Voie lactée
        ctx.setShadow(offset: .zero, blur: 0.004 * E, color: CGColor(gray: 0, alpha: 0.85))

        let fPetit = NSFont.systemFont(ofSize: 0.0135 * E) as CTFont
        var x = marge
        let k = hLogo / Bandeau.logoHaut                    // points de l'écran par point de l'image
        var base = marge + Bandeau.logoBase * k
        if let im = logos[version] ?? logos[1] ?? logos[2], im.size.height > 0 {
            let p = NSGraphicsContext.current?.imageInterpolation
            NSGraphicsContext.current?.imageInterpolation = .high
            let l = im.size.width * k * Bandeau.logoHaut / im.size.height
            im.draw(in: NSRect(x: x, y: marge, width: l, height: hLogo))
            if let p = p { NSGraphicsContext.current?.imageInterpolation = p }
            x += l + 0.45 * corpsTitre
        } else {                                            // sans image : le titre en police système
            let fTitre = NSFont.systemFont(ofSize: corpsTitre, weight: .semibold) as CTFont
            base = marge + (hLogo - CTFontGetCapHeight(fTitre)) / 2
            let titre = ligne("GAIA DR4", fTitre, 0.95, 0.12 * corpsTitre)
            ctx.textPosition = CGPoint(x: x, y: base); CTLineDraw(titre, ctx)
            x += largeur(titre) + 0.45 * corpsTitre
        }
        let by = ligne("by EspaceLollini.com", fPetit, 0.82)
        ctx.textPosition = CGPoint(x: x, y: base); CTLineDraw(by, ctx)
        if !etoiles.isEmpty {
            x += largeur(by) + 0.9 * CTFontGetSize(fPetit)
            let et = ligne(etoiles, fPetit, 0.62)
            ctx.textPosition = CGPoint(x: x, y: base); CTLineDraw(et, ctx)
        }
        if !mesures.isEmpty {
            let m = ligne(mesures, fPetit, 0.7)
            ctx.textPosition = CGPoint(x: bounds.width - marge - largeur(m), y: base); CTLineDraw(m, ctx)
        }
        // aide (0.9) : à droite, en remontant à partir de la ligne des mesures ; touches en colonne au bord droit
        if !aide.isEmpty {
            let fTouche = NSFont.systemFont(ofSize: 0.0135 * E, weight: .semibold) as CTFont
            let pas = (1.6 * CTFontGetSize(fPetit)).rounded()
            let touches = aide.map { ligne($0.touche, fTouche, 0.95) }
            let colonne = touches.map { largeur($0) }.max() ?? 0
            var y = base + pas
            for (i, a) in aide.enumerated().reversed() {
                let t = touches[i], q = ligne(a.quoi, fPetit, 0.78)
                ctx.textPosition = CGPoint(x: bounds.width - marge - largeur(t), y: y); CTLineDraw(t, ctx)
                ctx.textPosition = CGPoint(x: bounds.width - marge - colonne - 0.9 * CTFontGetSize(fPetit) - largeur(q), y: y)
                CTLineDraw(q, ctx)
                y += pas
            }
        }
    }
}

// Annonces (r26) : nom de la destination, distance qui reste, messages (luminosité, pause...) : en bas à gauche,
// au-dessus du bandeau, en Lucida Grande comme avant, à la définition de l'écran. Redessinées seulement quand le
// texte change ; le fondu est celui de la vue (alphaValue), sans redessin.
final class Annonces: NSView {
    private var lignes: [String] = []
    private var corps: CGFloat = 20
    var hauteurEcran: CGFloat = 1080 { didSet { if hauteurEcran != oldValue { needsDisplay = true } } }
    override var isOpaque: Bool { false }
    override func hitTest(_ p: NSPoint) -> NSView? { nil }

    func montrer(_ l: [String], corps c: CGFloat, opacite: CGFloat) {
        if l != lignes || abs(c - corps) > 0.01 { lignes = l; corps = c; needsDisplay = true }
        let a = lignes.isEmpty ? 0 : opacite
        if abs(alphaValue - a) > 0.004 { alphaValue = a }
    }

    override func draw(_ r: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext, !lignes.isEmpty else { return }
        let police = NSFont(name: "Lucida Grande", size: corps) ?? NSFont.systemFont(ofSize: corps)
        let a: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): police as CTFont,
            NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: 1, alpha: 1)]
        let interligne = ceil(corps * 1.45), marge = (28 * hauteurEcran / 1080).rounded()
        ctx.saveGState()
        defer { ctx.restoreGState() }
        ctx.textMatrix = .identity
        ctx.setShadow(offset: .zero, blur: corps * 0.18, color: CGColor(gray: 0, alpha: 0.85))
        for (i, l) in lignes.enumerated() {
            let t = CTLineCreateWithAttributedString(NSAttributedString(string: l, attributes: a) as CFAttributedString)
            ctx.textPosition = CGPoint(x: marge, y: marge - police.descender + CGFloat(lignes.count - 1 - i) * interligne)
            CTLineDraw(t, ctx)
        }
    }
}
