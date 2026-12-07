// SPDX-License-Identifier: GPL-2.0-or-later
import Metal
import QuartzCore
import SwiftUI
import UIKit

/// Display surface for the OpenXR Metal compositor.
/// The runtime draws a left/right side-by-side stereo frame into this layer.
final class HuskVRMetalCompositorView: UIView {
    override class var layerClass: AnyClass { CAMetalLayer.self }

    private var metalLayer: CAMetalLayer { layer as! CAMetalLayer }

    override init(frame: CGRect) {
        super.init(frame: frame)
        configure()
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        configure()
    }

    private func configure() {
        metalLayer.pixelFormat = .bgra8Unorm
        metalLayer.framebufferOnly = true
        metalLayer.displaySyncEnabled = true
        metalLayer.maximumDrawableCount = 3
        metalLayer.allowsNextDrawableTimeout = true
        metalLayer.contentsScale = window?.screen.scale ?? UIScreen.main.scale
        updateDrawableSize()
    }

    override func didMoveToWindow() {
        super.didMoveToWindow()
        metalLayer.contentsScale = window?.screen.scale ?? UIScreen.main.scale
        updateDrawableSize()
        if window != nil {
            husk_vr_metal_attach_layer(Unmanaged.passUnretained(metalLayer).toOpaque())
        } else {
            husk_vr_metal_detach_layer(Unmanaged.passUnretained(metalLayer).toOpaque())
        }
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        updateDrawableSize()
        if window != nil {
            husk_vr_metal_attach_layer(Unmanaged.passUnretained(metalLayer).toOpaque())
        }
    }

    private func updateDrawableSize() {
        let scale = metalLayer.contentsScale
        metalLayer.drawableSize = CGSize(width: bounds.width * scale,
                                         height: bounds.height * scale)
    }

    deinit {
        husk_vr_metal_detach_layer(Unmanaged.passUnretained(metalLayer).toOpaque())
    }
}

/// Embed this view in the VR screen; it intentionally does not replace Husk's
/// normal desktop/emulator display.
struct HuskVRMetalCompositorDisplay: UIViewRepresentable {
    func makeUIView(context: Context) -> HuskVRMetalCompositorView {
        HuskVRMetalCompositorView(frame: .zero)
    }
    func updateUIView(_ uiView: HuskVRMetalCompositorView, context: Context) {}
}
