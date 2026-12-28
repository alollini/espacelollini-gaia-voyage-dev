// GaiaVoyage — le gaz des nébuleuses (r34 à r36). Même calcul que PC/gaz.c, où tout est expliqué ; né dans Gaia pour Mac OS 9
// (devenu GaiaBench : visuel3d.inc, dépôt classic-mac-tools). nebules.bin (Outils/monde/gaz.py) : par nébuleuse, quelques centaines de taches placées dans l'espace, rangées
// de la plus importante à la moins importante ; chacune est un rectangle face à la caméra, couché le long des filaments, avec la texture de sa
// zone (floue, bouclée, droite, fils). Du fond vers l'avant, elle ajoute sa lumière et voile ce qui est derrière (vsGaz, fsGaz) ; r36 : les
// taches de poussière, sans lumière, assombrissent ce qui est derrière elles.
import Foundation
import Metal
import simd

final class Gaz {
    struct Tache {                                         // place (pc), rayon, lumière, opacité, direction du fil, allongement, rangée de textures
        let p: SIMD3<Double>, r: Double, c: SIMD3<Double>, a: Double, fil: SIMD3<Double>, allonge: Double, matiere: UInt32
        let noire: Bool                                    // r36 : de la poussière : a est alors son épaisseur
    }
    struct Nuage { let c: SIMD3<Double>, R: Double, flou: Double, t: [Tache], poids: [Double] }      // poids : lumière cumulée des taches
    static let taches = 2000, maximum = 10000, flottants = 12, opacite = 0.9, blanc = 4.0      // GAZ_TACHES, GAZ_MAX, GAZ_F, GAZ_OPACITE, GAZ_TEX de PC/gv.h
    let nuages: [Nuage], texture: MTLTexture
    private let tampons: [MTLBuffer]                       // quatre : trois images peuvent être en vol

    init?(donnees d: Data, device: MTLDevice, file: MTLCommandQueue) {
        guard d.count > 32, d.prefix(4) == Data("GVGZ".utf8) else { return nil }
        func entier(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }
        func reel(_ o: Int) -> Double { Double(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Float.self) }) }
        func court(_ o: Int) -> Int { Int(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt16.self) }) }
        func signe(_ o: Int) -> Double { Double(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: Int16.self) }) }
        let n = entier(8), m = entier(12), pos = entier(16), taille = entier(20)
        guard entier(4) == 3, n > 0, n <= 200, m >= n, m <= n * Gaz.taches, pos == 32 + 80 * n + 16 * m, pos + taille == d.count,
              let im = decoderImage(d.subdata(in: pos..<(pos + taille))), im.largeur == im.hauteur else { return nil }
        var l: [Nuage] = []
        for i in 0..<n {
            let e = 32 + 80 * i, R = reel(e + 60), lum = reel(e + 64) / 65025, k = R / 32767
            let t0 = entier(e + 68), nt = entier(e + 72)   // r36 : chaque nébuleuse a ses taches : la première, le nombre
            guard nt > 0, nt <= Gaz.taches, t0 <= m, t0 + nt <= m else { return nil }
            var t: [Tache] = [], poids = [0.0]
            t.reserveCapacity(nt); poids.reserveCapacity(nt + 1)
            for j in 0..<nt {
                let o = 32 + 80 * n + 16 * (t0 + j)
                let r = Double(court(o + 6)) / 65535
                let b = [UInt8](d[(d.startIndex + o + 8)..<(d.startIndex + o + 16)])
                let v = SIMD3<Double>(Double(b[0]), Double(b[1]), Double(b[2])), vif = max(v.x, v.y, v.z) / 255
                let p = SIMD3<Double>(signe(o), signe(o + 2), signe(o + 4))
                let f = SIMD3<Double>(Double(Int8(bitPattern: b[4])), Double(Int8(bitPattern: b[5])), Double(Int8(bitPattern: b[6])))
                let noire = b[0] | b[1] | b[2] == 0, allonge = pow(12.0, Double(b[7] >> 2) / 63)
                t.append(Tache(p: p * k, r: r * R, c: (v * v) * lum, a: Double(b[3]) / 255 * (noire ? 6 : 1.4), fil: f / 127, allonge: allonge,
                               matiere: UInt32(b[7] & 3) * 4, noire: noire))
                let surface = r * r, force = vif * vif + 1e-5
                poids.append(poids[j] + force * surface)
            }
            l.append(Nuage(c: SIMD3<Double>(reel(e + 48), reel(e + 52), reel(e + 56)), R: R, flou: reel(e + 76), t: t, poids: poids))
        }
        // la texture : un seul gris (racine de la lumière), niveaux réduits par le GPU
        let c = im.largeur
        var gris = [UInt8](repeating: 0, count: c * c)
        for i in 0..<(c * c) { gris[i] = im.pixels[4 * i] }
        let dt = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: c, height: c, mipmapped: true)
        dt.usage = [.shaderRead, .renderTarget]
        let tm = (0..<4).compactMap { _ in device.makeBuffer(length: Gaz.maximum * Gaz.flottants * 4, options: .storageModeShared) }
        guard tm.count == 4, let tex = device.makeTexture(descriptor: dt),
              let cmd = file.makeCommandBuffer(), let blit = cmd.makeBlitCommandEncoder() else { return nil }
        gris.withUnsafeBytes {
            tex.replace(region: MTLRegionMake2D(0, 0, c, c), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: c)
        }
        blit.generateMipmaps(for: tex)
        blit.endEncoding()
        cmd.commit()
        cmd.waitUntilCompleted()
        nuages = l; texture = tex; tampons = tm
    }

    private static func doux(_ x: Double) -> Double { let t = min(max(x, 0), 1); return t * t * (3 - 2 * t) }

    // l'écart d'un calque avec sa tache : au hasard, toujours le même, à l'opposé pour le calque suivant
    private static func ecart(_ j: Int, _ k: Int, _ calques: Int) -> SIMD3<Double> {
        let h = UInt32(truncatingIfNeeded: j + 1) &* 0x9E3779B1
        let a = Double(h >> 16) * (6.283185307 / 65536) + Double(k) * 6.283185307 / Double(calques)
        let z = (Double(h & 0xFFFF) / 32768 - 1) * (k & 1 == 1 ? -1.0 : 1.0), r = (1 - z * z).squareRoot()
        return SIMD3<Double>(r * cos(a), r * sin(a), z)
    }

    // Les taches de l'image, du fond vers l'avant (12 flottants chacune : centre, demi-axe le long du fil ; demi-axe en travers, allure, flou ;
    // rouge, vert, bleu, opacité ; négative : une épaisseur de poussière). part : 0 à 1, la part des taches qu'une nébuleuse proche a le droit de montrer (niveau de qualité) ;
    // calques par tache : 1 (TEST, MINIMAL), 2 (MEDIUM), 3 (ENORME). Rend aussi devant (r36) : la distance du devant de la nébuleuse la plus
    // grande à l'écran, et l'inverse de l'épaisseur où les étoiles passent derrière elle (0 : aucune).
    func image(_ numero: Int, _ cam: Camera, _ W: Double, _ H: Double, focale: Double, eclat: Double, part: Double,
               calques voulus: Int) -> (MTLBuffer, Int, SIMD2<Double>) {
        let tampon = tampons[numero % 4], calques = min(max(voulus, 1), 3)
        let taille = [1, 1, 0.86, 0.80][calques], ecarts = [0, 0, 0.42, 0.55][calques]
        let lumiere = 1 / (Double(calques) * taille * taille)
        let sortie = tampon.contents().bindMemory(to: Float.self, capacity: Gaz.maximum * Gaz.flottants)
        let ech = H / 1080, coin = (W * W + H * H).squareRoot() * 0.5 / focale
        var vus: [(l: Double, i: Int)] = [], grande = 0.0, devant = SIMD2<Double>(0, 0)
        for (i, q) in nuages.enumerated() {
            let v = q.c - cam.pos, l = length(v), z = dot(v, cam.avant), px = q.R * focale / (l + 0.3 * q.R) / ech
            if z < -1.5 * q.R || px < 2.5 { continue }
            let cote = max(l * l - z * z, 0).squareRoot(), bord = (max(z, 0) + q.R) * coin
            if cote - 1.9 * q.R > bord { continue }
            vus.append((l, i))
            if px > grande { grande = px; devant = SIMD2<Double>(max(l - 0.25 * q.R, 0), 2 / q.R) }
        }
        vus.sort { $0.l > $1.l }
        var no = 0
        for vu in vus {
            let q = nuages[vu.i], px = q.R * focale / (vu.l + 0.3 * q.R) / ech, nt = q.t.count, montrees = min(max(24, Int(Double(nt) * part)), nt)
            // nf taches, un nombre à virgule ; une tache naît à 7 % de son opacité et monte en fondu à mesure qu'on approche
            let nf = 5 + 1.35 * px * part * Double(nt) / 640, large = min(0.6 * nf + 3, 0.4 * Double(montrees)), n = min(montrees, Int(nf))
            var fondu = [Double](repeating: 1, count: n), lum = 0.0
            for j in 0..<n {
                let a = (nf - Double(j)) / large
                if a < 1 { fondu[j] = 0.07 + 0.93 * Gaz.doux(a) }
                lum += fondu[j] * (q.poids[j + 1] - q.poids[j])
            }
            let gain = min(q.poids[nt] / lum, 1.6), entree = px < 8 ? (px - 2.5) / 5.5 : 1.0, e = Gaz.opacite * entree
            // de loin, un gaz flou et fondu : textures adoucies, taches plus larges et moins étirées ; le contraste vient en approchant
            let loin = 1 - Gaz.doux(log2(px / 220) / 1.95), large2 = 1 + 1.1 * loin
            let grand = taille * large2, clair = lumiere * (1 + 0.08 * loin) / (large2 * large2)
            let dc = q.c - cam.pos
            var ordre: [(l: Double, p: SIMD3<Double>, j: Int, k: Int)] = []
            ordre.reserveCapacity(n * calques)
            for j in 0..<n {
                let t = q.t[j], r = t.r * grand
                for k in 0..<calques {
                    var p = dc + t.p                       // rangées par distance : tourner la tête ne change pas l'ordre
                    if calques > 1 { p += Gaz.ecart(j, k, calques) * (ecarts * t.r) }
                    if dot(p, cam.avant) > 0.45 * r { ordre.append((length(p), p, j, k)) }
                }
            }
            ordre.sort { $0.l > $1.l }
            for o in ordre where no < Gaz.maximum {
                let t = q.t[o.j], z = dot(o.p, cam.avant), s = focale / z, rayon = t.r * grand, allonge = 1 + (t.allonge - 1) * (1 - 0.5 * loin)
                var a = e * fondu[o.j]
                if z < 1.6 * rayon { a *= (z / rayon - 0.45) / 1.15 }      // la caméra entre dedans : elle s'efface
                let X = W * 0.5 + dot(o.p, cam.droite) * s, Y = H * 0.5 - dot(o.p, cam.haut) * s, r = rayon * s
                // la tache est couchée le long de son fil ; vu en bout, il raccourcit
                let fx = dot(t.fil, cam.droite), fy = -dot(t.fil, cam.haut), l2 = fx * fx + fy * fy, l = l2.squareRoot() + 1e-6
                let vue = allonge * l2 + max(1 - l2, 0) / allonge
                let fin = r * vue.squareRoot(), mince = r / allonge.squareRoot()
                let lon = max(fin, 1.5), lar = max(mince, 1.5), D = lon + lar      // jamais plus mince que 3 pixels : sinon elle scintille
                if X + D < 0 || Y + D < 0 || X - D > W || Y - D > H { continue }
                a *= clair * (fin * mince) / (lon * lar)
                let ux = fx / l, uy = fy / l, force = a * gain * eclat * Gaz.blanc, c = t.c * force
                let h = UInt32(truncatingIfNeeded: o.j + 700 * vu.i) &* 2654435761, k = UInt32(o.k)
                let texture = t.matiere + (((h >> 30) + k) & 3), sens = ((h >> 28) + k) & 3      // 4 textures par matière, 4 sens
                let w = sortie + Gaz.flottants * no
                w[0] = Float(X); w[1] = Float(Y); w[2] = Float(ux * lon); w[3] = Float(uy * lon)
                w[4] = Float(-uy * lar); w[5] = Float(ux * lar); w[6] = Float(texture + 16 * sens); w[7] = Float(loin + (1 - loin) * q.flou)
                w[8] = Float(c.x); w[9] = Float(c.y); w[10] = Float(c.z); w[11] = Float(t.noire ? -a / Gaz.opacite * t.a : min(a * gain * t.a, 1))
                no += 1
            }
        }
        return (tampon, no, devant)
    }
}
