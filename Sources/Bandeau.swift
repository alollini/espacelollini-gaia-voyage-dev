// GaiaVoyage — bandeau du bas (plein écran) : logo de l'ESA, « GAIA DR4 » dans la police de l'ESA,
// « by EspaceLollini.com » en petite police système, suivi de « now showing 4.0M stars from 15.2M » (0.10 : dans la langue choisie) ; au bout de
// la même ligne, les mesures (app de test seulement, 0.8) et, au-dessus, l'aide des touches (0.9 : touches H ou ?).
// Dessiné par AppKit par-dessus l'image Metal : il reste net à la définition native de l'écran, même quand les
// étoiles sont calculées en 1 080 lignes puis agrandies. Redessiné une fois par seconde au plus : coût négligeable.
//
// Police : Marque/ESA.otf (dossier du projet, ou sa copie dans l'app et l'économiseur). Ses minuscules « r » et
// « e » donnent chacune le logo complet de l'ESA (« r » plein, « e » en lignes) ; ses capitales écrivent GAIA DR4.
// Sans elle : un logo en image (png, pdf…) s'il y en a un dans Marque, et le titre en police système.
// Tout est placé d'après les mesures exactes des glyphes (CoreText) : logo posé sur la marge du bas, capitales du
// titre centrées sur la hauteur du logo, petite ligne sur la même ligne de base.
import AppKit
import CoreText

final class Bandeau: NSView {
    var hauteurEcran: CGFloat = 1080 { didSet { needsDisplay = true } }   // référence des tailles (points)
    var mesures = "" { didSet { if mesures != oldValue { needsDisplay = true } } }
    var etoiles = "" { didSet { if etoiles != oldValue { needsDisplay = true } } }
    var version = 1 { didSet { if version != oldValue { needsDisplay = true } } }   // 1 = logo plein, 2 = en lignes
    var aide: [(touche: String, quoi: String)] = [] { didSet { needsDisplay = true } }  // de haut en bas
    private var logo: NSImage?                   // logo en image (seulement sans la police de l'ESA)
    private var police: CTFontDescriptor?        // police de l'ESA, si trouvée dans Marque

    init(ressources: Ressources) {
        super.init(frame: .zero)
        wantsLayer = true
        for u in Bandeau.fichiers(ressources) {
            switch u.pathExtension.lowercased() {
            case "png", "pdf", "tif", "tiff", "jpg", "jpeg", "heic", "svg":
                if logo == nil { logo = NSImage(contentsOf: u) }
            case "otf", "ttf", "ttc", "otc":
                guard police == nil,
                      let ds = CTFontManagerCreateFontDescriptorsFromURL(u as CFURL) as? [CTFontDescriptor], !ds.isEmpty
                else { continue }
                police = ds[0]                    // utilisée directement : rien à installer dans le système
            default: continue
            }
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

        let fTitre: CTFont = police.map { CTFontCreateWithFontDescriptor($0, corpsTitre, nil) }
                             ?? NSFont.systemFont(ofSize: corpsTitre, weight: .semibold) as CTFont
        let fPetit = NSFont.systemFont(ofSize: 0.0135 * E) as CTFont
        var x = marge, hautLogo = hLogo

        if let p = police {
            // Logo : le glyphe s'étend de -0,17 à +0,63 em (0,8 em de haut) ; corps = hauteur voulue / 0,8.
            // On mesure le glyphe pour le poser exactement : bas sur la marge, bord gauche sur x.
            let f = CTFontCreateWithFontDescriptor(p, hLogo / 0.8, nil)
            var car = [UniChar](version == 2 ? "e".utf16 : "r".utf16), g = [CGGlyph](repeating: 0, count: 1)
            if CTFontGetGlyphsForCharacters(f, &car, &g, 1), g[0] != 0 {
                let b = CTFontGetBoundingRectsForGlyphs(f, .horizontal, &g, nil, 1)
                let l = ligne(version == 2 ? "e" : "r", f, 0.95)
                ctx.textPosition = CGPoint(x: x - b.minX, y: marge - b.minY)
                CTLineDraw(l, ctx)
                x += b.width + 0.016 * E
                hautLogo = b.height
            }
        } else if let im = logo, im.size.height > 0 {
            let l = hLogo * im.size.width / im.size.height
            im.draw(in: NSRect(x: x, y: marge, width: l, height: hLogo))
            x += l + 0.012 * E
        }
        // ligne de base commune : les capitales du titre centrées sur la hauteur du logo
        let base = marge + (hautLogo - CTFontGetCapHeight(fTitre)) / 2
        let titre = ligne("GAIA DR4", fTitre, 0.95, police == nil ? 0.12 * corpsTitre : 0.04 * corpsTitre)
        ctx.textPosition = CGPoint(x: x, y: base); CTLineDraw(titre, ctx)
        x += largeur(titre) + 0.45 * corpsTitre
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
