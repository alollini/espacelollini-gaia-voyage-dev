// GaiaVoyage — le gaz des nébuleuses (r34). Même calcul que PC/gaz.c, où tout est expliqué ; né dans Gaia pour Mac OS 9
// (Portable/mac9/visuel3d.inc). nebules.bin (Outils/monde/nebules.py) : par nébuleuse, 640 taches placées dans l'espace, rangées de la plus
// lumineuse à la moins lumineuse ; chacune est un carré face à la caméra, avec une texture de volutes. Du fond vers
// l'avant, elle ajoute sa lumière et voile ce qui est derrière (vsGaz, fsGaz dans GaiaVoyage.metal).
import Foundation
import Metal
import simd

final class Gaz {
    struct Tache { let p: SIMD3<Double>; let r: Double; let c: SIMD3<Double>; let a: Double; let lisse: Bool }     // pc ; lumière ; opacité
    struct Nuage { let c: SIMD3<Double>; let R: Double; let t: [Tache]; let poids: [Double] }      // poids : lumière cumulée des taches
    static let maximum = 6000, opacite = 0.9, blanc = 4.0      // GAZ_MAX, GAZ_OPACITE, GAZ_TEX de PC/gv.h
    let nuages: [Nuage], texture: MTLTexture, nt: Int
    private let tampons: [MTLBuffer]                           // quatre : trois images peuvent être en vol

    init?(donnees d: Data, device: MTLDevice, file: MTLCommandQueue) {
        guard d.count > 32, d.prefix(4) == Data("GVGZ".utf8) else { return nil }
        func entier(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func reel(_ o: Int) -> Double { Double(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Float.self) }) }
        func court(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt16.self) }) }
        func signe(_ o: Int) -> Double { Double(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Int16.self) }) }
        let n = entier(8), m = entier(12), pos = entier(16), taille = entier(20)
        guard entier(4) == 1, n > 0, n <= 200, m > 0, m <= 640, pos == 32 + 80 * n + 12 * n * m, pos + taille == d.count,
              let im = decoderImage(d.subdata(in: pos..<(pos + taille))), im.largeur == im.hauteur else { return nil }
        var l: [Nuage] = []
        for i in 0..<n {
            let e = 32 + 80 * i, R = reel(e + 60), lum = reel(e + 64) / 65025, k = R / 32767
            var t: [Tache] = [], poids = [0.0]
            t.reserveCapacity(m); poids.reserveCapacity(m + 1)
            for j in 0..<m {
                let o = 32 + 80 * n + 12 * (m * i + j)
                let r = Double(court(o + 6)) / 65535
                let b = [UInt8](d[(d.startIndex + o + 8)..<(d.startIndex + o + 12)])
                let v = SIMD3<Double>(Double(b[0]), Double(b[1]), Double(b[2])), vif = max(v.x, v.y, v.z) / 255
                let p = SIMD3<Double>(signe(o), signe(o + 2), signe(o + 4))
                t.append(Tache(p: p * k, r: r * R, c: (v * v) * lum, a: Double(b[3]) / 255, lisse: b[3] & 1 == 1))
                let surface = r * r, force = vif * vif + 1e-5
                poids.append(poids[j] + force * surface)
            }
            l.append(Nuage(c: SIMD3<Double>(reel(e + 48), reel(e + 52), reel(e + 56)), R: R, t: t, poids: poids))
        }
        // la texture : un seul gris (racine de la lumière), niveaux réduits par le GPU
        let c = im.largeur
        var gris = [UInt8](repeating: 0, count: c * c)
        for i in 0..<(c * c) { gris[i] = im.pixels[4 * i] }
        let dt = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: c, height: c, mipmapped: true)
        dt.usage = [.shaderRead, .renderTarget]
        let tm = (0..<4).compactMap { _ in device.makeBuffer(length: Gaz.maximum * 32, options: .storageModeShared) }
        guard tm.count == 4, let tex = device.makeTexture(descriptor: dt),
              let cmd = file.makeCommandBuffer(), let blit = cmd.makeBlitCommandEncoder() else { return nil }
        gris.withUnsafeBytes {
            tex.replace(region: MTLRegionMake2D(0, 0, c, c), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: c)
        }
        blit.generateMipmaps(for: tex)
        blit.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
        nuages = l; texture = tex; nt = m; tampons = tm
    }

    private static func doux(_ x: Double) -> Double { let t = min(max(x, 0), 1); return t * t * (3 - 2 * t) }

    // Les taches de l'image, du fond vers l'avant (8 flottants chacune : x, y, rayon en pixels, allure ; rouge, vert, bleu, opacité).
    // part : 0 à 1, la part des 640 taches qu'une nébuleuse proche a le droit de montrer (niveau de qualité).
    func image(_ n: Int, _ cam: Camera, _ W: Double, _ H: Double, focale: Double, eclat: Double, part: Double) -> (MTLBuffer, Int) {
        let tampon = tampons[n % 4]
        let sortie = tampon.contents().bindMemory(to: Float.self, capacity: Gaz.maximum * 8)
        let ech = H / 1080, coin = (W * W + H * H).squareRoot() * 0.5 / focale, montrees = max(24, Int(Double(nt) * part))
        var vus: [(l: Double, i: Int)] = []
        for (i, q) in nuages.enumerated() {
            let v = q.c - cam.pos, l = length(v), z = dot(v, cam.avant), px = q.R * focale / (l + 0.3 * q.R) / ech
            if z < -1.5 * q.R || px < 2.5 { continue }
            let cote = max(l * l - z * z, 0).squareRoot(), bord = (max(z, 0) + q.R) * coin
            if cote - 1.9 * q.R > bord { continue }
            vus.append((l, i))
        }
        vus.sort { $0.l > $1.l }
        var no = 0
        for vu in vus {
            let q = nuages[vu.i], px = q.R * focale / (vu.l + 0.3 * q.R) / ech
            // nf taches, un nombre à virgule ; une tache naît à 7 % de son opacité et monte en fondu à mesure qu'on approche
            let nf = 5 + 1.35 * px * part, large = min(0.6 * nf + 3, 0.4 * Double(montrees)), n = min(montrees, Int(nf))
            var fondu = [Double](repeating: 1, count: n), lum = 0.0
            for j in 0..<n {
                let a = (nf - Double(j)) / large
                if a < 1 { fondu[j] = 0.07 + 0.93 * Gaz.doux(a) }
                lum += fondu[j] * (q.poids[j + 1] - q.poids[j])
            }
            let gain = min(q.poids[nt] / lum, 1.6), entree = px < 8 ? (px - 2.5) / 5.5 : 1.0, e = Gaz.opacite * gain * entree
            let dc = q.c - cam.pos
            var ordre: [(z: Double, j: Int)] = []
            ordre.reserveCapacity(n)
            for j in 0..<n {
                let p = dc + q.t[j].p                      // rangées par distance : tourner la tête ne change pas l'ordre
                if dot(p, cam.avant) > 0.45 * q.t[j].r { ordre.append((length(p), j)) }
            }
            ordre.sort { $0.z > $1.z }
            for o in ordre where no < Gaz.maximum {
                let t = q.t[o.j], p = dc + t.p, z = dot(p, cam.avant), s = focale / z
                var a = e * fondu[o.j]
                if z < 1.6 * t.r { a *= (z / t.r - 0.45) / 1.15 }      // la caméra entre dedans : elle s'efface
                let X = W * 0.5 + dot(p, cam.droite) * s, Y = H * 0.5 - dot(p, cam.haut) * s, r = t.r * s
                if X + r < 0 || Y + r < 0 || X - r > W || Y - r > H { continue }
                let force = a * eclat * Gaz.blanc, c = t.c * force, h = UInt32(truncatingIfNeeded: o.j + 700 * vu.i) &* 2654435761
                let w = sortie + 8 * no
                w[0] = Float(X); w[1] = Float(Y); w[2] = Float(r); w[3] = Float(t.lisse ? h >> 27 : 32 + (h >> 16) % 96)          // 8 sens ; 4 volutes lisses, 12 fouillées
                w[4] = Float(c.x); w[5] = Float(c.y); w[6] = Float(c.z); w[7] = Float(min(a * t.a * 1.4, 1))
                no += 1
            }
        }
        return (tampon, no)
    }
}
