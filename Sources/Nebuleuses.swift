// GaiaVoyage — nébuleuses en volume : nebuleuses.bin (préparé par Outils/preparer_nebuleuses.py).
// Chaque nébuleuse = une photo calibrée (vue de la Terre) + un modèle de profondeur (cuvette ou coquille) ;
// fsNebuleuse lance des rayons dans ce volume. Une seule texture de bruit 3D, partagée par toutes.
import Foundation
import Metal
import simd

// Même disposition que « struct Nebuleuse » dans GaiaVoyage.metal (12 vecteurs de 4 flottants)
struct ParamNebuleuse {
    var centre, est, nord, visee, bmin, bmax, forme, epaisseur, ell0, ell1, ell2, rendu: SIMD4<Float>
}

final class Nebuleuses {
    struct Une {
        let nom: String
        var p: ParamNebuleuse
        let image: MTLTexture
        let sphereCentre: SIMD3<Double>   // sphère englobante (pc, repère galactique) : test de visibilité
        let sphereRayon: Double
    }
    let liste: [Une]
    let bruit: MTLTexture

    // Format (version 3, petit-boutiste) : « GVNB », version, nombre, côté du bruit ; un bloc de 256 octets par
    // nébuleuse (nom ; à 64 : origine, axes est, nord, visée, étendue x0 y0 lx ly ; à 128 : forme ; à 160 : largeur,
    // hauteur, position de l'image, type ; à 176 : z min, z max, échelle ; à 188 : ellipsoïde et rayon moyen ;
    // à 228 : échelle du bruit ; à 232 : taille de l'image) ; les photos en JPEG (sRGB ; WebP en 0.6-0.7) ; le bruit (octets).
    init?(url: URL, device: MTLDevice, file: MTLCommandQueue) {
        guard let d = try? Data(contentsOf: url, options: .alwaysMapped), d.count >= 16,
              d.prefix(4) == Data("GVNB".utf8) else { return nil }
        func entier(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func reel(_ o: Int) -> Float { d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Float.self) } }
        func vec(_ o: Int) -> SIMD4<Float> { SIMD4(reel(o), reel(o + 4), reel(o + 8), 0) }
        func dbl(_ v: SIMD4<Float>) -> SIMD3<Double> { SIMD3(Double(v.x), Double(v.y), Double(v.z)) }
        guard entier(4) == 3 else { return nil }
        let n = entier(8), nb = entier(12)
        guard n > 0, n < 256, nb >= 8, nb <= 256, d.count >= 16 + 256 * n else { return nil }
        var fin = 16 + 256 * n
        var l: [Une] = []
        for i in 0..<n {
            let b = 16 + 256 * i
            let nom = String(decoding: d.subdata(in: b..<(b + 64)).prefix { $0 != 0 }, as: UTF8.self)
            let w = entier(b + 160), h = entier(b + 164), pos = entier(b + 168), type = entier(b + 172)
            let taille = entier(b + 232)
            guard w > 0, h > 0, w <= 8192, h <= 8192, taille > 0, pos + taille <= d.count,
                  let im = decoderImage(d.subdata(in: pos..<(pos + taille))), im.largeur == w, im.hauteur == h
            else { return nil }
            // sRGB : le GPU convertit en lumière linéaire à la lecture (et pour les versions réduites)
            let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm_srgb, width: w, height: h,
                                                                mipmapped: true)
            desc.usage = [.shaderRead, .renderTarget]      // renderTarget : pour generateMipmaps, par prudence
            guard let tex = device.makeTexture(descriptor: desc) else { return nil }
            im.pixels.withUnsafeBytes {
                tex.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: w * 4)
            }
            fin = max(fin, pos + taille)
            let x0 = reel(b + 112), y0 = reel(b + 116), lx = reel(b + 120), ly = reel(b + 124)
            let zlo = reel(b + 176), zhi = reel(b + 180), echelle = reel(b + 184)
            var centre = vec(b + 64); centre.w = Float(type)
            let p = ParamNebuleuse(
                centre: centre, est: vec(b + 76), nord: vec(b + 88), visee: vec(b + 100),
                bmin: SIMD4(x0, y0, zlo, echelle), bmax: SIMD4(x0 + lx, y0 + ly, zhi, 0),
                forme: SIMD4(reel(b + 128), reel(b + 132), reel(b + 136), reel(b + 156)),
                epaisseur: SIMD4(reel(b + 140), reel(b + 144), reel(b + 148), reel(b + 152)),
                ell0: SIMD4(reel(b + 188), reel(b + 192), reel(b + 196), reel(b + 200)),
                ell1: SIMD4(reel(b + 204), reel(b + 208), reel(b + 212), reel(b + 216)),
                ell2: SIMD4(reel(b + 220), reel(b + 228), reel(b + 224), 0),   // Q23, échelle du bruit, rayon moyen
                rendu: SIMD4(0, 96, lx / Float(w), Float(nb)))
            let m = SIMD3<Double>(Double(x0 + 0.5 * lx), Double(y0 + 0.5 * ly), Double(0.5 * (zlo + zhi)))
            let c = dbl(p.centre) + m.x * dbl(p.est) + m.y * dbl(p.nord) + m.z * dbl(p.visee)
            let ray = 0.5 * sqrt(Double(lx * lx + ly * ly + (zhi - zlo) * (zhi - zlo)))
            l.append(Une(nom: nom, p: p, image: tex, sphereCentre: c, sphereRayon: ray))
        }
        // versions réduites des photos (vue de loin, sans fourmillement), calculées par le GPU
        guard let cmd = file.makeCommandBuffer(), let blit = cmd.makeBlitCommandEncoder() else { return nil }
        for une in l { blit.generateMipmaps(for: une.image) }
        blit.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()

        // Bruit 3D : r8, répété dans les trois directions ; niveaux réduits calculés ici (moyennes 2 × 2 × 2)
        guard fin + nb * nb * nb <= d.count else { return nil }
        let dn = MTLTextureDescriptor()
        dn.textureType = .type3D
        dn.pixelFormat = .r8Unorm
        dn.width = nb; dn.height = nb; dn.depth = nb
        dn.mipmapLevelCount = Int(log2(Double(nb)).rounded(.down)) + 1
        dn.usage = .shaderRead
        guard let tb = device.makeTexture(descriptor: dn) else { return nil }
        var niveau = [UInt8](d[fin..<(fin + nb * nb * nb)])
        var c = nb
        for niv in 0..<dn.mipmapLevelCount {
            niveau.withUnsafeBytes {
                tb.replace(region: MTLRegionMake3D(0, 0, 0, c, c, c), mipmapLevel: niv, slice: 0,
                           withBytes: $0.baseAddress!, bytesPerRow: c, bytesPerImage: c * c)
            }
            if c < 2 { break }
            let m = c / 2
            var r = [UInt8](repeating: 0, count: m * m * m)
            for z in 0..<m { for y in 0..<m { for x in 0..<m {
                var t = 0
                for dz in 0..<2 { for dy in 0..<2 { for dx in 0..<2 {
                    t += Int(niveau[((2 * z + dz) * c + (2 * y + dy)) * c + (2 * x + dx)])
                }}}
                r[(z * m + y) * m + x] = UInt8((t + 4) / 8)
            }}}
            niveau = r; c = m
        }
        bruit = tb
        liste = l
    }

    // La sphère englobante touche-t-elle le champ de la caméra ?
    static func visible(_ c: SIMD3<Double>, _ R: Double, _ cam: Camera, tanX: Double, tanY: Double) -> Bool {
        let v = c - cam.pos
        if length(v) <= R { return true }                    // caméra dedans
        let x = dot(v, cam.droite), y = dot(v, cam.haut), z = dot(v, cam.avant)
        if z < -R { return false }
        let nx = sqrt(1 + tanX * tanX), ny = sqrt(1 + tanY * tanY)
        if (x - z * tanX) / nx > R || (-x - z * tanX) / nx > R { return false }
        if (y - z * tanY) / ny > R || (-y - z * tanY) / ny > R { return false }
        return true
    }
}
