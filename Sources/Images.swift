// GaiaVoyage — images compressées : la carte de la Voie lactée (WebP depuis la 0.11 ; PNG de 0.8 à 0.10), le voile
// H-alpha (PNG), le centre galactique et les photos des nébuleuses (JPEG). 0.11 : WebP de retour, puisque la 0.11
// demande macOS 12 (ImageIO lit le WebP depuis macOS 11) ; sous Windows et Linux il faudra libwebp (voir PLAN.txt).
// ImageIO (macOS) décode ces images ; on recopie les pixels tels quels, sans conversion de couleur ni
// prémultiplication : ce sont des données (brillances codées), pas seulement des couleurs à afficher.
import Foundation
import CoreGraphics
import ImageIO

func decoderImage(_ donnees: Data) -> (largeur: Int, hauteur: Int, pixels: [UInt8])? {
    guard let src = CGImageSourceCreateWithData(donnees as CFData, nil),
          let img = CGImageSourceCreateImageAtIndex(src, 0, nil) else { return nil }
    let w = img.width, h = img.height
    guard w > 0, h > 0, w <= 16384, h <= 16384 else { return nil }
    // même espace de couleur que l'image : CoreGraphics n'a rien à convertir (sinon sRGB, celui du fichier)
    var espaces: [CGColorSpace] = []
    if let e = img.colorSpace, e.model == .rgb { espaces.append(e) }
    if let e = CGColorSpace(name: CGColorSpace.sRGB) { espaces.append(e) }
    var px = [UInt8](repeating: 255, count: w * h * 4)
    for espace in espaces {
        let ok = px.withUnsafeMutableBytes { b -> Bool in
            guard let ctx = CGContext(data: b.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                                      space: espace, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { return false }
            ctx.interpolationQuality = .none
            ctx.draw(img, in: CGRect(x: 0, y: 0, width: w, height: h))    // ligne 0 en mémoire = haut de l'image
            return true
        }
        if ok { return (w, h, px) }
    }
    return nil
}
