// SPDX-License-Identifier: GPL-2.0-or-later
import AVFoundation
import SwiftUI

/// Development surface for validating the phone-mounted viewer host.
/// It intentionally does not claim that an OpenXR client or Quest APK is running.
struct HuskVRHostView: View {
    @Environment(\.dismiss) private var dismiss
    @State private var tracking = false
    @State private var status = "Tracking is stopped."
    @State private var starting = false

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            HuskVRMetalCompositorDisplay()
                .ignoresSafeArea()

            // Simple full-screen 50/50 split: left eye on the left, right eye on the right.
            Rectangle()
                .fill(.white.opacity(0.28))
                .frame(width: 1)
                .ignoresSafeArea()
                .allowsHitTesting(false)

            VStack(spacing: 12) {
                HStack {
                    Button("Close") {
                        stopTracking()
                        dismiss()
                    }
                    .buttonStyle(.bordered)
                    Spacer()
                    Text("HUSK VR LAB")
                        .font(.caption.weight(.bold))
                        .tracking(1.2)
                        .foregroundStyle(.white.opacity(0.8))
                }
                Spacer()
                VStack(spacing: 8) {
                    Text(status)
                        .font(.footnote)
                        .multilineTextAlignment(.center)
                        .foregroundStyle(.white)
                    HStack(spacing: 12) {
                        Button {
                            startTracking()
                        } label: {
                            Label(starting ? "Starting…" : "Start 6DoF", systemImage: "move.3d")
                        }
                        .disabled(tracking || starting)
                        .buttonStyle(.borderedProminent)

                        Button {
                            stopTracking()
                        } label: {
                            Label("Stop", systemImage: "stop.fill")
                        }
                        .disabled(!tracking)
                        .buttonStyle(.bordered)
                    }
                    Text("The stereo surface stays black until an OpenXR client submits frames.")
                        .font(.caption2)
                        .multilineTextAlignment(.center)
                        .foregroundStyle(.white.opacity(0.65))
                }
                .padding(16)
                .background(.ultraThinMaterial, in: RoundedRectangle(cornerRadius: 18))
            }
            .padding(.horizontal, 16)
            .padding(.top, 12)
            .padding(.bottom, 24)
        }
        .preferredColorScheme(.dark)
        .onDisappear { stopTracking() }
    }

    private func startTracking() {
        guard !tracking && !starting else { return }
        starting = true
        status = "Checking camera permission…"
        Task {
            let authorization = AVCaptureDevice.authorizationStatus(for: .video)
            let granted: Bool
            switch authorization {
            case .authorized:
                granted = true
            case .notDetermined:
                granted = await AVCaptureDevice.requestAccess(for: .video)
            default:
                granted = false
            }

            guard granted else {
                await MainActor.run {
                    status = "Camera permission is unavailable. Enable it in iOS Settings to test 6DoF."
                    starting = false
                }
                return
            }

            let result = husk_vr_arkit_start()
            await MainActor.run {
                starting = false
                if result.rawValue == 0 {
                    tracking = true
                    status = "ARKit session started. Move slowly while tracking initializes."
                } else {
                    status = "ARKit could not start (code \(result.rawValue))."
                }
            }
        }
    }

    private func stopTracking() {
        guard tracking || starting else { return }
        husk_vr_arkit_stop()
        husk_vr_arkit_clear_runtime_snapshot()
        tracking = false
        starting = false
        status = "Tracking is stopped."
    }
}
