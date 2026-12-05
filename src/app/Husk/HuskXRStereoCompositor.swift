// SPDX-License-Identifier: GPL-2.0-or-later
import Metal
import MetalKit
import QuartzCore
import SwiftUI
import UIKit

/// Side-by-side stereo compositor foundation.
///
/// External renderers may submit one MTLTexture per eye. When no source is
/// submitted, the compositor renders a calibration grid into independent eye
/// targets. Lens distortion defaults to zero until a headset profile is known.
final class HuskXRStereoRenderer: NSObject, MTKViewDelegate {
    static let shared = HuskXRStereoRenderer()

    private struct CompositeParams {
        var k1: Float
        var k2: Float
        var eye: Float
        var padding: Float = 0
    }

    private struct CalibrationParams {
        var eye: Float
        var frame: Float
        var padding = SIMD2<Float>(repeating: 0)
    }

    private let lock = NSLock()
    private var device: MTLDevice?
    private var queue: MTLCommandQueue?
    private var compositePipeline: MTLRenderPipelineState?
    private var calibrationPipeline: MTLRenderPipelineState?
    private var sampler: MTLSamplerState?
    private var eyeTargets: [MTLTexture?] = [nil, nil]
    private var submittedEyeTextures: [MTLTexture?] = [nil, nil]
    private var distortion: SIMD2<Float> = .zero
    private var frameCounter: UInt64 = 0
    private var loggedDeviceFailure = false

    private override init() { super.init() }

    /// Submit a source texture for one eye. Pass nil to restore its calibration
    /// target. The texture must belong to the compositor's Metal device.
    func submitEyeTexture(_ texture: MTLTexture?, eye: Int) {
        guard (0..<2).contains(eye) else { return }
        lock.lock()
        submittedEyeTextures[eye] = texture
        lock.unlock()
    }

    /// Radial lens-warp coefficients. Keep at zero until measured for the
    /// actual headset lenses; arbitrary values can make the image unusable.
    func setLensDistortion(k1: Float, k2: Float) {
        lock.lock()
        distortion = SIMD2<Float>(k1, k2)
        lock.unlock()
    }

    private func buildPipelines(for view: MTKView) -> Bool {
        guard let dev = view.device else { return false }
        if device === dev, compositePipeline != nil, calibrationPipeline != nil {
            return true
        }

        device = dev
        queue = dev.makeCommandQueue()
        let shader = """
        #include <metal_stdlib>
        using namespace metal;

        struct VOut {
            float4 position [[position]];
            float2 uv;
        };

        vertex VOut xr_fullscreen_vertex(uint id [[vertex_id]]) {
            const float2 p[3] = { float2(-1.0, -1.0),
                                  float2( 3.0, -1.0),
                                  float2(-1.0,  3.0) };
            VOut out;
            out.position = float4(p[id], 0.0, 1.0);
            out.uv = p[id] * 0.5 + 0.5;
            return out;
        }

        fragment float4 xr_calibration_fragment(
            VOut in [[stage_in]],
            constant float4 &params [[buffer(0)]]) {
            float2 uv = in.uv;
            float2 grid = abs(fract(uv * 12.0) - 0.5);
            float line = 1.0 - step(0.485, max(grid.x, grid.y));
            float center = 1.0 - step(0.012, max(abs(uv.x - 0.5), abs(uv.y - 0.5)));
            float eye = params.x;
            float pulse = 0.5 + 0.5 * sin(params.y * 0.04);
            float3 base = eye < 0.5 ? float3(0.08, 0.28, 0.48)
                                    : float3(0.38, 0.12, 0.28);
            float3 color = base * (0.35 + pulse * 0.15);
            color += line * float3(0.18, 0.22, 0.25);
            color = mix(color, float3(1.0, 0.85, 0.2), center);
            return float4(color, 1.0);
        }

        fragment float4 xr_composite_fragment(
            VOut in [[stage_in]],
            texture2d<float> eyeTexture [[texture(0)]],
            sampler smp [[sampler(0)]],
            constant float4 &params [[buffer(0)]]) {
            float2 centered = (in.uv - 0.5) * 2.0;
            float r2 = dot(centered, centered);
            float scale = 1.0 + params.x * r2 + params.y * r2 * r2;
            float2 uv = 0.5 + centered * scale * 0.5;
            if (any(uv < 0.0) || any(uv > 1.0)) {
                return float4(0.0, 0.0, 0.0, 1.0);
            }
            return float4(eyeTexture.sample(smp, uv).rgb, 1.0);
        }
        """

        do {
            let library = try dev.makeLibrary(source: shader, options: nil)
            guard let vertex = library.makeFunction(name: "xr_fullscreen_vertex"),
                  let calibration = library.makeFunction(name: "xr_calibration_fragment"),
                  let composite = library.makeFunction(name: "xr_composite_fragment") else {
                return false
            }

            let calibrationDesc = MTLRenderPipelineDescriptor()
            calibrationDesc.vertexFunction = vertex
            calibrationDesc.fragmentFunction = calibration
            calibrationDesc.colorAttachments[0].pixelFormat = view.colorPixelFormat
            calibrationPipeline = try dev.makeRenderPipelineState(descriptor: calibrationDesc)

            let compositeDesc = MTLRenderPipelineDescriptor()
            compositeDesc.vertexFunction = vertex
            compositeDesc.fragmentFunction = composite
            compositeDesc.colorAttachments[0].pixelFormat = view.colorPixelFormat
            compositePipeline = try dev.makeRenderPipelineState(descriptor: compositeDesc)

            let samplerDesc = MTLSamplerDescriptor()
            samplerDesc.minFilter = .linear
            samplerDesc.magFilter = .linear
            samplerDesc.sAddressMode = .clampToEdge
            samplerDesc.tAddressMode = .clampToEdge
            sampler = dev.makeSamplerState(descriptor: samplerDesc)
            return sampler != nil
        } catch {
            if !loggedDeviceFailure {
                NSLog("HuskXR Metal pipeline creation failed: %@", String(describing: error))
                loggedDeviceFailure = true
            }
            return false
        }
    }

    private func ensureEyeTargets(width: Int, height: Int) -> Bool {
        guard let device else { return false }
        if eyeTargets.allSatisfy({ $0?.width == width && $0?.height == height }) {
            return true
        }

        let desc = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: .bgra8Unorm,
            width: max(1, width),
            height: max(1, height),
            mipmapped: false
        )
        desc.usage = [.renderTarget, .shaderRead]
        desc.storageMode = .private
        guard let left = device.makeTexture(descriptor: desc),
              let right = device.makeTexture(descriptor: desc) else {
            return false
        }
        eyeTargets = [left, right]
        return true
    }

    private func renderCalibration(into texture: MTLTexture,
                                   eye: Int,
                                   frame: UInt64,
                                   commandBuffer: MTLCommandBuffer) {
        guard let calibrationPipeline else { return }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(
            red: 0.015, green: 0.02, blue: 0.03, alpha: 1
        )
        guard let encoder = commandBuffer.makeRenderCommandEncoder(descriptor: pass) else {
            return
        }
        var params = SIMD4<Float>(Float(eye), Float(frame % 10000), 0, 0)
        encoder.setRenderPipelineState(calibrationPipeline)
        encoder.setFragmentBytes(&params, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }

    func draw(in view: MTKView) {
        guard let drawable = view.currentDrawable else { return }
        lock.lock()
        defer { lock.unlock() }

        guard buildPipelines(for: view),
              let queue,
              let compositePipeline,
              let sampler else { return }

        let width = max(1, Int(view.drawableSize.width / 2))
        let height = max(1, Int(view.drawableSize.height))
        guard ensureEyeTargets(width: width, height: height),
              let leftTarget = eyeTargets[0],
              let rightTarget = eyeTargets[1],
              let commandBuffer = queue.makeCommandBuffer() else { return }

        let predicted = UInt64(max(0, CACurrentMediaTime()) * 1_000_000_000)
        var frame = HuskXRFrameState()
        guard husk_xr_frame_begin(predicted, true, &frame) else { return }
        var submitted = false
        defer { _ = husk_xr_frame_end(frame.frame_index, submitted) }

        frameCounter &+= 1
        let targets = [leftTarget, rightTarget]
        let sources = submittedEyeTextures
        for eye in 0..<2 {
            if let source = sources[eye], source.device === device {
                continue
            }
            renderCalibration(into: targets[eye], eye: eye,
                              frame: frameCounter, commandBuffer: commandBuffer)
        }

        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = drawable.texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(
            red: 0, green: 0, blue: 0, alpha: 1
        )
        guard let encoder = commandBuffer.makeRenderCommandEncoder(descriptor: pass) else {
            return
        }

        encoder.setRenderPipelineState(compositePipeline)
        encoder.setFragmentSamplerState(sampler, index: 0)
        for eye in 0..<2 {
            let viewport = MTLViewport(
                originX: Double(eye * width),
                originY: 0,
                width: Double(width),
                height: Double(height),
                znear: 0,
                zfar: 1
            )
            encoder.setViewport(viewport)
            let source = sources[eye].flatMap { $0.device === device ? $0 : nil } ?? targets[eye]
            encoder.setFragmentTexture(source, index: 0)
            var params = SIMD4<Float>(distortion.x, distortion.y, Float(eye), 0)
            encoder.setFragmentBytes(&params, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        encoder.endEncoding()
        commandBuffer.present(drawable)
        commandBuffer.commit()
        submitted = true
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        lock.lock()
        eyeTargets = [nil, nil]
        lock.unlock()
    }
}

struct HuskXRStereoView: UIViewRepresentable {
    func makeCoordinator() -> HuskXRStereoRenderer { HuskXRStereoRenderer.shared }

    func makeUIView(context: Context) -> MTKView {
        let device = MTLCreateSystemDefaultDevice()
        let view = MTKView(frame: .zero, device: device)
        view.colorPixelFormat = .bgra8Unorm
        view.framebufferOnly = false
        view.preferredFramesPerSecond = 60
        view.isPaused = false
        view.enableSetNeedsDisplay = false
        view.delegate = context.coordinator
        return view
    }

    func updateUIView(_ view: MTKView, context: Context) {}
}

struct HuskXRStereoPreview: View {
    var body: some View {
        VStack(spacing: 16) {
            HuskXRStereoView()
                .aspectRatio(2.0, contentMode: .fit)
                .clipShape(RoundedRectangle(cornerRadius: 12))
                .padding(.horizontal)
            VStack(alignment: .leading, spacing: 8) {
                Text("Two independent eye targets are rendered and composited side by side.")
                    .font(.headline)
                Text("This is a Metal compositor calibration scene. A game renderer can submit its left and right MTLTexture through HuskXRStereoRenderer.shared. Lens distortion remains disabled until the headset optics are calibrated.")
                    .font(.footnote)
                    .foregroundStyle(.secondary)
            }
            .padding(.horizontal)
            Spacer()
        }
        .navigationTitle("Stereo compositor")
        .navigationBarTitleDisplayMode(.inline)
    }
}
