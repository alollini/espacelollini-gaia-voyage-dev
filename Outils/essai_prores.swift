// GaiaVoyage — essai (machines de GitHub) : processeur graphique présent ? formats d'image acceptés par l'écriture
// ProRes 422 HQ d'AVFoundation, et précision gardée (dégradé relu en Y'CbCr 16 bits : nombre de niveaux distincts).
// swift Outils/essai_prores.swift
import AVFoundation
import Metal

print("Metal : \(MTLCreateSystemDefaultDevice()?.name ?? "aucun processeur graphique")")
let W = 256, H = 16
let formats: [(String, OSType, Int)] = [("32BGRA", kCVPixelFormatType_32BGRA, 4), ("l64r", 0x6C363472, 8),
                                        ("b64a", 0x62363461, 8), ("RGhA", kCVPixelFormatType_64RGBAHalf, 8)]
for (nom, format, octets) in formats {
    let url = URL(fileURLWithPath: "/tmp/essai_\(nom).mov")
    try? FileManager.default.removeItem(at: url)
    do {
        let w = try AVAssetWriter(outputURL: url, fileType: .mov)
        let entree = AVAssetWriterInput(mediaType: .video, outputSettings: [
            AVVideoCodecKey: AVVideoCodecType.proRes422HQ, AVVideoWidthKey: W, AVVideoHeightKey: H,
            AVVideoColorPropertiesKey: [AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
                                        AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
                                        AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2]])
        let ad = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: entree, sourcePixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: format, kCVPixelBufferWidthKey as String: W,
            kCVPixelBufferHeightKey as String: H])
        w.add(entree)
        guard w.startWriting() else { print("\(nom) : écriture refusée : \(w.error?.localizedDescription ?? "?")"); continue }
        w.startSession(atSourceTime: .zero)
        var ok = true
        for i in 0..<3 {
            while !entree.isReadyForMoreMediaData { usleep(1000) }
            guard let pool = ad.pixelBufferPool else { print("\(nom) : pas de tampons"); ok = false; break }
            var pb: CVPixelBuffer?
            CVPixelBufferPoolCreatePixelBuffer(nil, pool, &pb)
            guard let b = pb else { print("\(nom) : tampon impossible"); ok = false; break }
            CVPixelBufferLockBaseAddress(b, [])
            let base = CVPixelBufferGetBaseAddress(b)!, rangee = CVPixelBufferGetBytesPerRow(b)
            for y in 0..<H {
                for x in 0..<W {
                    let v = 0.2 + 0.1 * Double(x) / Double(W - 1)            // dégradé de 0,2 à 0,3
                    let p = base + y * rangee + x * octets
                    switch nom {
                    case "32BGRA":
                        let q = UInt8((v * 255).rounded())
                        p.storeBytes(of: q, as: UInt8.self); (p + 1).storeBytes(of: q, as: UInt8.self)
                        (p + 2).storeBytes(of: q, as: UInt8.self); (p + 3).storeBytes(of: 255, as: UInt8.self)
                    case "l64r":
                        let q = UInt16((v * 65535).rounded())
                        for c in 0..<3 { (p + 2 * c).storeBytes(of: q.littleEndian, as: UInt16.self) }
                        (p + 6).storeBytes(of: UInt16(65535), as: UInt16.self)
                    case "b64a":
                        let q = UInt16((v * 65535).rounded())
                        p.storeBytes(of: UInt16(65535).bigEndian, as: UInt16.self)
                        for c in 1...3 { (p + 2 * c).storeBytes(of: q.bigEndian, as: UInt16.self) }
                    default:
                        #if arch(arm64)
                        let q = Float16(Float(v))
                        for c in 0..<3 { (p + 2 * c).storeBytes(of: q, as: Float16.self) }
                        (p + 6).storeBytes(of: Float16(1), as: Float16.self)
                        #endif
                    }
                }
            }
            CVPixelBufferUnlockBaseAddress(b, [])
            if !ad.append(b, withPresentationTime: CMTime(value: CMTimeValue(i), timescale: 60)) {
                print("\(nom) : image refusée : \(w.error?.localizedDescription ?? "?")"); ok = false; break
            }
        }
        entree.markAsFinished()
        let s = DispatchSemaphore(value: 0)
        w.finishWriting { s.signal() }
        s.wait()
        guard ok, w.status == .completed else { print("\(nom) : échec : \(w.error?.localizedDescription ?? "?")"); continue }
        // relecture : Y' sur la première ligne, 16 bits
        let a = AVURLAsset(url: url)
        guard let piste = a.tracks(withMediaType: .video).first else { print("\(nom) : pas de piste"); continue }
        let r = try AVAssetReader(asset: a)
        let sortie = AVAssetReaderTrackOutput(track: piste, outputSettings: [
            kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_4444AYpCbCr16])
        r.add(sortie); r.startReading()
        guard let e = sortie.copyNextSampleBuffer(), let ib = CMSampleBufferGetImageBuffer(e) else {
            print("\(nom) : relecture impossible"); continue
        }
        CVPixelBufferLockBaseAddress(ib, .readOnly)
        let rb = CVPixelBufferGetBaseAddress(ib)!
        var niveaux = Set<UInt16>()
        for x in 0..<W { niveaux.insert(rb.load(fromByteOffset: x * 8 + 2, as: UInt16.self)) }   // A, Y', Cb, Cr
        CVPixelBufferUnlockBaseAddress(ib, .readOnly)
        print("\(nom) : accepté ; \(niveaux.count) niveaux distincts de Y' sur le dégradé (8 bits : environ 26, 10 bits : environ 100)")
    } catch {
        print("\(nom) : erreur \(error)")
    }
}
