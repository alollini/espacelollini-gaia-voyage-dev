import Foundation
public enum MTLPixelFormat { case r8Unorm, rgba8Unorm, rgba8Unorm_srgb, bgra8Unorm, bgra8Unorm_srgb, rgba16Float, rgba16Unorm, bgr10a2Unorm, r32Float, rg32Float, rgba32Float, r16Float, rg16Float, invalid }
public struct MTLTextureUsage: OptionSet { public let rawValue: Int; public init(rawValue: Int) { self.rawValue = rawValue }; public static let shaderRead = MTLTextureUsage(rawValue: 1), renderTarget = MTLTextureUsage(rawValue: 4), shaderWrite = MTLTextureUsage(rawValue: 2) }
public struct MTLResourceOptions: OptionSet { public let rawValue: Int; public init(rawValue: Int) { self.rawValue = rawValue }; public static let storageModeShared = MTLResourceOptions([]), storageModePrivate = MTLResourceOptions(rawValue: 32), storageModeManaged = MTLResourceOptions(rawValue: 16) }
public struct MTLRegion {}
public func MTLRegionMake2D(_ a: Int, _ b: Int, _ c: Int, _ d: Int) -> MTLRegion { MTLRegion() }

public typealias CFTimeInterval = Double
public func CACurrentMediaTime() -> CFTimeInterval { 0 }
public func MTLRegionMake3D(_ a: Int, _ b: Int, _ c: Int, _ d: Int, _ e: Int, _ f: Int) -> MTLRegion { MTLRegion() }
public struct MTLSize { public var width, height, depth: Int; public init(width: Int, height: Int, depth: Int) { self.width = width; self.height = height; self.depth = depth } }
public struct MTLOrigin { public init(x: Int, y: Int, z: Int) {} }
public struct MTLClearColor { public init(red: Double, green: Double, blue: Double, alpha: Double) {} }
public enum MTLStorageMode { case shared, managed, `private`, memoryless }
public enum MTLTextureType { case type2D, type3D }
public enum MTLLoadAction { case dontCare, load, clear }
public enum MTLStoreAction { case dontCare, store }
public enum MTLBlendFactor { case zero, one, sourceAlpha, oneMinusSourceAlpha }
public enum MTLBlendOperation { case add }
public enum MTLPrimitiveType { case point, line, triangle, triangleStrip }
public enum MTLGPUFamily { case mac1, mac2, apple7 }
public class MTLTextureDescriptor { public init() {}; public var usage: MTLTextureUsage = [], storageMode = MTLStorageMode.shared, textureType = MTLTextureType.type2D, pixelFormat = MTLPixelFormat.r8Unorm, width = 1, height = 1, depth = 1, mipmapLevelCount = 1; public static func texture2DDescriptor(pixelFormat: MTLPixelFormat, width: Int, height: Int, mipmapped: Bool) -> MTLTextureDescriptor { MTLTextureDescriptor() } }
public protocol MTLResource: AnyObject {}
public class MTLTexture: MTLResource { public var width = 1, height = 1, pixelFormat = MTLPixelFormat.r8Unorm; public func replace(region: MTLRegion, mipmapLevel: Int, withBytes: UnsafeRawPointer, bytesPerRow: Int) {}; public func replace(region: MTLRegion, mipmapLevel: Int, slice: Int, withBytes: UnsafeRawPointer, bytesPerRow: Int, bytesPerImage: Int) {} }
public class MTLBuffer: MTLResource { let p: UnsafeMutableRawPointer; public let length: Int; init(_ n: Int) { length = n; p = .allocate(byteCount: n, alignment: 16) }; public func contents() -> UnsafeMutableRawPointer { p } }
public class MTLDrawable {}
public class MTLRenderPipelineState {}
public class MTLComputePipelineState { public var threadExecutionWidth = 1, maxTotalThreadsPerThreadgroup = 1 }
public class MTLFunction {}
public class MTLLibrary { public func makeFunction(name: String) -> MTLFunction? { nil } }
public class MTLCompileOptions { public init() {}; public var preprocessorMacros: [String: NSObject]?; public var fastMathEnabled = true }
public class MTLRenderPipelineColorAttachmentDescriptor { public var pixelFormat = MTLPixelFormat.invalid, isBlendingEnabled = false, rgbBlendOperation = MTLBlendOperation.add, alphaBlendOperation = MTLBlendOperation.add, sourceRGBBlendFactor = MTLBlendFactor.one, destinationRGBBlendFactor = MTLBlendFactor.one, sourceAlphaBlendFactor = MTLBlendFactor.one, destinationAlphaBlendFactor = MTLBlendFactor.one }
public class A1 { public subscript(i: Int) -> MTLRenderPipelineColorAttachmentDescriptor! { get { MTLRenderPipelineColorAttachmentDescriptor() } set {} } }
public class MTLRenderPipelineDescriptor { public init() {}; public var vertexFunction: MTLFunction?, fragmentFunction: MTLFunction?; public var colorAttachments = A1() }
public class MTLRenderPassColorAttachmentDescriptor { public var texture: MTLTexture?, loadAction = MTLLoadAction.clear, storeAction = MTLStoreAction.store, clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0) }
public class A2 { public subscript(i: Int) -> MTLRenderPassColorAttachmentDescriptor! { get { MTLRenderPassColorAttachmentDescriptor() } set {} } }
public class MTLRenderPassDescriptor { public init() {}; public var colorAttachments = A2() }
public class MTLCommandEncoder { public func endEncoding() {} }
public class MTLBlitCommandEncoder: MTLCommandEncoder { public func generateMipmaps(for: MTLTexture) {}; public func fill(buffer: MTLBuffer, range: Range<Int>, value: UInt8) {}; public func copy(from: MTLBuffer, sourceOffset: Int, to: MTLBuffer, destinationOffset: Int, size: Int) {}
  public func copy(from: MTLTexture, sourceSlice: Int, sourceLevel: Int, sourceOrigin: MTLOrigin, sourceSize: MTLSize, to: MTLBuffer, destinationOffset: Int, destinationBytesPerRow: Int, destinationBytesPerImage: Int) {} }
public class MTLRenderCommandEncoder: MTLCommandEncoder { public func setRenderPipelineState(_ p: MTLRenderPipelineState) {}
  public func setVertexBytes(_ p: UnsafeRawPointer, length: Int, index: Int) {}; public func setFragmentBytes(_ p: UnsafeRawPointer, length: Int, index: Int) {}
  public func setVertexBuffer(_ b: MTLBuffer?, offset: Int, index: Int) {}; public func setFragmentBuffer(_ b: MTLBuffer?, offset: Int, index: Int) {}
  public func setFragmentTexture(_ t: MTLTexture?, index: Int) {}; public func setVertexTexture(_ t: MTLTexture?, index: Int) {}
  public func drawPrimitives(type: MTLPrimitiveType, vertexStart: Int, vertexCount: Int) {}; public func drawPrimitives(type: MTLPrimitiveType, vertexStart: Int, vertexCount: Int, instanceCount: Int) {}
  public func drawPrimitives(type: MTLPrimitiveType, indirectBuffer: MTLBuffer, indirectBufferOffset: Int) {} }
public class MTLComputeCommandEncoder: MTLCommandEncoder { public func setComputePipelineState(_ p: MTLComputePipelineState) {}; public func setBuffer(_ b: MTLBuffer?, offset: Int, index: Int) {}; public func setBytes(_ p: UnsafeRawPointer, length: Int, index: Int) {}; public func setTexture(_ t: MTLTexture?, index: Int) {}
  public func setThreadgroupMemoryLength(_ n: Int, index: Int) {}; public func dispatchThreadgroups(_ a: MTLSize, threadsPerThreadgroup: MTLSize) {}; public func dispatchThreads(_ a: MTLSize, threadsPerThreadgroup: MTLSize) {}; public func dispatchThreadgroups(indirectBuffer: MTLBuffer, indirectBufferOffset: Int, threadsPerThreadgroup: MTLSize) {} 
  public func useResource(_ r: MTLResource, usage: Int) {} }
public class MTLCommandBuffer { public var gpuStartTime = 0.0, gpuEndTime = 0.0, error: Error?, label: String?; public func makeBlitCommandEncoder() -> MTLBlitCommandEncoder? { MTLBlitCommandEncoder() }; public func makeRenderCommandEncoder(descriptor: MTLRenderPassDescriptor) -> MTLRenderCommandEncoder? { nil }; public func makeComputeCommandEncoder() -> MTLComputeCommandEncoder? { nil }; public func commit() {}; public func waitUntilCompleted() {}; public func present(_ d: MTLDrawable) {}; public func addCompletedHandler(_ f: @escaping (MTLCommandBuffer) -> Void) {} }
public class MTLCommandQueue { public init() {}; public func makeCommandBuffer() -> MTLCommandBuffer? { MTLCommandBuffer() } }
public class MTLDevice { public init() {}; public var name = "", registryID: UInt64 = 0, recommendedMaxWorkingSetSize: UInt64 = 0, isLowPower = false, hasUnifiedMemory = true
  public func makeBuffer(length: Int, options: MTLResourceOptions) -> MTLBuffer? { MTLBuffer(length) }; public func makeBuffer(bytes: UnsafeRawPointer, length: Int, options: MTLResourceOptions) -> MTLBuffer? { MTLBuffer(length) }; public func makeTexture(descriptor: MTLTextureDescriptor) -> MTLTexture? { MTLTexture() }
  public func supportsFamily(_ f: MTLGPUFamily) -> Bool { true }; public func makeCommandQueue() -> MTLCommandQueue? { nil }; public func makeLibrary(source: String, options: MTLCompileOptions?) throws -> MTLLibrary { MTLLibrary() }
  public func makeRenderPipelineState(descriptor: MTLRenderPipelineDescriptor) throws -> MTLRenderPipelineState { MTLRenderPipelineState() }; public func makeComputePipelineState(function: MTLFunction) throws -> MTLComputePipelineState { MTLComputePipelineState() } }
public class CAMetalDrawable: MTLDrawable { public let texture = MTLTexture() }
