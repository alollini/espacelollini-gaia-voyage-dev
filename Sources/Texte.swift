// GaiaVoyage — annonces : le texte est dessiné par CoreText dans une petite image en niveaux de gris
// (valeur = couverture du pixel par les lettres), puis composé par le shader final en lumière linéaire.
import AppKit
import CoreText
import Metal

final class Texte {
    private(set) var texture: MTLTexture?
    private(set) var largeur = 0, hauteur = 0
    private var dernier = ""

    func maj(_ lignes: [String], corps: CGFloat, device: MTLDevice) {
        let cle = lignes.joined(separator: "\n") + "|\(corps)"
        if cle == dernier { return }
        dernier = cle
        let police = NSFont(name: "Lucida Grande", size: corps) ?? NSFont.systemFont(ofSize: corps)
        // couleur prise dans le contexte (blanc) : plus sûr que l'attribut de couleur d'AppKit
        let attributs: [NSAttributedString.Key: Any] = [
            .font: police, NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true]
        let ctl = lignes.map { CTLineCreateWithAttributedString(NSAttributedString(string: $0, attributes: attributs) as CFAttributedString) }
        let interligne = ceil(corps * 1.45)
        let marge = 6
        let w = Int(ceil(ctl.map { CTLineGetTypographicBounds($0, nil, nil, nil) }.max() ?? 0)) + 2 * marge
        let h = Int(interligne) * max(lignes.count, 1) + 2 * marge
        let rangee = (w + 15) & ~15
        guard w > 2 * marge,
              let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: rangee,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)
        else { texture = nil; return }
        ctx.setFillColor(gray: 0, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: w, height: h))
        ctx.setShouldAntialias(true)
        ctx.setAllowsFontSmoothing(false)                // pas d'épaississement artificiel des traits
        ctx.textMatrix = .identity
        ctx.setFillColor(gray: 1, alpha: 1)
        for (i, l) in ctl.enumerated() {
            ctx.textPosition = CGPoint(x: CGFloat(marge),
                                       y: CGFloat(h - marge) - police.ascender - CGFloat(i) * interligne)
            CTLineDraw(l, ctx)
        }
        guard let donnees = ctx.data else { return }
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: w, height: h, mipmapped: false)
        desc.usage = .shaderRead
        guard let t = device.makeTexture(descriptor: desc) else { return }
        // CGContext range ses lignes du haut vers le bas : même ordre qu'une texture Metal
        t.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: donnees, bytesPerRow: rangee)
        texture = t; largeur = w; hauteur = h
    }
}
