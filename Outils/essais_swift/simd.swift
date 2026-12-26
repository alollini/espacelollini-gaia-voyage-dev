@_exported import Glibc
public func length(_ a: SIMD3<Double>) -> Double { (a * a).sum().squareRoot() }
public func length(_ a: SIMD3<Float>) -> Float { (a * a).sum().squareRoot() }
public func length(_ a: SIMD2<Double>) -> Double { (a * a).sum().squareRoot() }
public func dot(_ a: SIMD3<Double>, _ b: SIMD3<Double>) -> Double { (a * b).sum() }
public func dot(_ a: SIMD3<Float>, _ b: SIMD3<Float>) -> Float { (a * b).sum() }
public func normalize(_ a: SIMD3<Double>) -> SIMD3<Double> { a / length(a) }
public func normalize(_ a: SIMD3<Float>) -> SIMD3<Float> { a / length(a) }
public func cross(_ a: SIMD3<Double>, _ b: SIMD3<Double>) -> SIMD3<Double> { SIMD3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x) }
public func simd_length(_ a: SIMD3<Double>) -> Double { length(a) }
public func simd_max(_ a: SIMD3<Float>, _ b: SIMD3<Float>) -> SIMD3<Float> { pointwiseMax(a, b) }
public func simd_max(_ a: SIMD4<Float>, _ b: SIMD4<Float>) -> SIMD4<Float> { pointwiseMax(a, b) }
public func simd_max(_ a: SIMD3<Double>, _ b: SIMD3<Double>) -> SIMD3<Double> { pointwiseMax(a, b) }
public func dot(_ a: SIMD2<Double>, _ b: SIMD2<Double>) -> Double { (a * b).sum() }
public func dot(_ a: SIMD4<Float>, _ b: SIMD4<Float>) -> Float { (a * b).sum() }
public func length(_ a: SIMD2<Float>) -> Float { (a * a).sum().squareRoot() }
public struct simd_double3x3 { public init(rows: [SIMD3<Double>]) {}; public init(_ a: SIMD3<Double>, _ b: SIMD3<Double>, _ c: SIMD3<Double>) {}; public init(columns: (SIMD3<Double>, SIMD3<Double>, SIMD3<Double>)) {}; public var inverse: simd_double3x3 { self }; public var transpose: simd_double3x3 { self }; public var columns: (SIMD3<Double>, SIMD3<Double>, SIMD3<Double>) { (.zero, .zero, .zero) } }
public func * (_ a: simd_double3x3, _ b: SIMD3<Double>) -> SIMD3<Double> { b }
public func simd_length_squared(_ a: SIMD3<Double>) -> Double { (a * a).sum() }
public func simd_length_squared(_ a: SIMD3<Float>) -> Float { (a * a).sum() }
public func length_squared(_ a: SIMD3<Double>) -> Double { (a * a).sum() }
public struct simd_quatd { public var angle = 0.0, axis = SIMD3<Double>.zero; public init(angle: Double, axis: SIMD3<Double>) {}; public init(from: SIMD3<Double>, to: SIMD3<Double>) {}; public init(_ m: simd_double3x3) {}; public func act(_ v: SIMD3<Double>) -> SIMD3<Double> { v } ; public var inverse: simd_quatd { self }; public var conjugate: simd_quatd { self }; public var normalized: simd_quatd { self }; public init(ix: Double, iy: Double, iz: Double, r: Double) {}; public init(vector: SIMD4<Double>) {}; public var vector: SIMD4<Double> { .zero } }
public func simd_slerp(_ a: simd_quatd, _ b: simd_quatd, _ t: Double) -> simd_quatd { a }
public func * (_ a: simd_quatd, _ b: simd_quatd) -> simd_quatd { a }
