@_exported import Foundation
@_exported import Metal
public protocol MTKViewDelegate: AnyObject { func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize); func draw(in view: MTKView) }

public class MTKView { public var device: MTLDevice?, currentDrawable: CAMetalDrawable?, currentRenderPassDescriptor: MTLRenderPassDescriptor?, preferredFramesPerSecond = 60, drawableSize = CGSize(width: 1, height: 1), isPaused = false, colorPixelFormat = MTLPixelFormat.bgra8Unorm, delegate: MTKViewDelegate? }
