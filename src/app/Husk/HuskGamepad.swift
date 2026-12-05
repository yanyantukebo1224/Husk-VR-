// SPDX-License-Identifier: GPL-2.0-or-later
import Foundation
import GameController
import simd

/// Game controllers for the native runtime's games.
///
/// iOS's GameController framework does the hard part: a controller is paired in Settings › Bluetooth (or is wired, or MFi) and shows up here.
/// This reads each one and reports it to the runtime (husk_gamepad_*), which shows it to the running game as an Xbox-style Android controller:
/// buttons as key events, the sticks, triggers and D-pad as joystick motion. Only changes are sent on, so polling fast costs little.
@MainActor
final class HuskGamepads: ObservableObject {
    static let shared = HuskGamepads()

    /// The controllers connected now, by the name iOS gives them, for the screen to show.
    @Published private(set) var names: [String] = []

    /// The bits of the button mask (husk-tl-gamepad.h, TL_PAD_*).
    private enum Bit: UInt32 {
        case a = 0, b, x, y, l1, r1, thumbL, thumbR, start, select, mode, dpadUp, dpadDown, dpadLeft, dpadRight
        var mask: UInt32 { 1 << rawValue }
    }
    private static let slots = 4

    private var slotOf: [ObjectIdentifier: Int] = [:]
    private var controllerIn: [Int: GCController] = [:]
    private var timer: Timer?
    private var started = false
    private var imuWorldAlignment: [Int: simd_quatf] = [:]

    private init() {}

    /// Begin watching. Safe to call again.
    func start() {
        guard !started else { return }
        started = true
        // Input while Husk is in the background is not wanted: the game is paused then too.
        GCController.shouldMonitorBackgroundEvents = false
        NotificationCenter.default.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.sync() }
        }
        NotificationCenter.default.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.sync() }
        }
        sync()
    }

    /// Match the runtime's controller slots to what iOS reports now.
    private func sync() {
        let present = GCController.controllers().filter { $0.extendedGamepad != nil }
        for (id, slot) in slotOf where !present.contains(where: { ObjectIdentifier($0) == id }) {
            husk_gamepad_disconnect(Int32(slot))
            husk_xr_controller_update(Int32(slot), DispatchTime.now().uptimeNanoseconds,
                                      false, 0, 0, 0, 0, 0, 0, 0)
            husk_xr_controller_pose_update(Int32(slot), DispatchTime.now().uptimeNanoseconds,
                                           0, 0, 0, 0, 0, 0, 1, false)
            imuWorldAlignment[slot] = nil
            controllerIn[slot] = nil
            slotOf[id] = nil
            HuskLog.log("pad", "controller \(slot) disconnected")
        }
        for controller in present where slotOf[ObjectIdentifier(controller)] == nil {
            guard let slot = (0..<Self.slots).first(where: { controllerIn[$0] == nil }) else { break }
            slotOf[ObjectIdentifier(controller)] = slot
            controllerIn[slot] = controller
            let name = controller.vendorName ?? controller.productCategory
            husk_gamepad_connect(Int32(slot), name)
            husk_xr_controller_update(Int32(slot), DispatchTime.now().uptimeNanoseconds,
                                      true, 0, 0, 0, 0, 0, 0, 0)
            HuskLog.log("pad", "controller \(slot) connected: \(name) (\(controller.productCategory))")
        }
        names = (0..<Self.slots).compactMap { controllerIn[$0]?.vendorName ?? controllerIn[$0]?.productCategory }
        if controllerIn.isEmpty {
            timer?.invalidate(); timer = nil
        } else if timer == nil {
            // 120 times a second, on the main run loop in every mode so that scrolling elsewhere does not stop it.
            let t = Timer(timeInterval: 1.0 / 120.0, repeats: true) { [weak self] _ in
                MainActor.assumeIsolated { self?.poll() }
            }
            RunLoop.main.add(t, forMode: .common)
            timer = t
        }
    }

    private func poll() {
        for (slot, controller) in controllerIn {
            guard let pad = controller.extendedGamepad else { continue }
            var buttons: UInt32 = 0
            func set(_ bit: Bit, _ input: GCControllerButtonInput?) { if input?.isPressed == true { buttons |= bit.mask } }
            set(.a, pad.buttonA); set(.b, pad.buttonB); set(.x, pad.buttonX); set(.y, pad.buttonY)
            set(.l1, pad.leftShoulder); set(.r1, pad.rightShoulder)
            set(.thumbL, pad.leftThumbstickButton); set(.thumbR, pad.rightThumbstickButton)
            set(.start, pad.buttonMenu); set(.select, pad.buttonOptions); set(.mode, pad.buttonHome)
            set(.dpadUp, pad.dpad.up); set(.dpadDown, pad.dpad.down); set(.dpadLeft, pad.dpad.left); set(.dpadRight, pad.dpad.right)
            let lx = pad.leftThumbstick.xAxis.value
            let ly = pad.leftThumbstick.yAxis.value
            let rx = pad.rightThumbstick.xAxis.value
            let ry = pad.rightThumbstick.yAxis.value
            let lt = pad.leftTrigger.value
            let rt = pad.rightTrigger.value
            husk_gamepad_update(Int32(slot), buttons, lx, ly, rx, ry, lt, rt)
            let timestamp = DispatchTime.now().uptimeNanoseconds
            husk_xr_controller_update(Int32(slot), timestamp,
                                      true, buttons, lx, ly, rx, ry, lt, rt)

            // Position follows the hand holding the Joy-Con; orientation follows its IMU.
            // This is a fused held-controller estimate, not standalone optical tracking.
            if let attitude = controller.motion?.attitude {
                let deviceQ = simd_quatf(ix: Float(attitude.x), iy: Float(attitude.y),
                                          iz: Float(attitude.z), r: Float(attitude.w))
                var position = [Float](repeating: 0, count: 3)
                var head = [Float](repeating: 0, count: 4)
                let valid = position.withUnsafeMutableBufferPointer { p in
                    head.withUnsafeMutableBufferPointer { q in
                        husk_xr_tracking_get_hand_anchor(Int32(min(slot, 1)),
                            p.baseAddress, q.baseAddress)
                    }
                }
                if valid {
                    let headQ = simd_quatf(ix: head[0], iy: head[1], iz: head[2], r: head[3])
                    if imuWorldAlignment[slot] == nil {
                        imuWorldAlignment[slot] = simd_mul(headQ, simd_inverse(deviceQ))
                    }
                    let worldQ = simd_mul(imuWorldAlignment[slot]!, deviceQ)
                    husk_xr_controller_pose_update(Int32(slot), timestamp,
                        position[0], position[1], position[2],
                        worldQ.imag.x, worldQ.imag.y, worldQ.imag.z, worldQ.real, true)
                } else {
                    husk_xr_controller_pose_update(Int32(slot), timestamp,
                        0, 0, 0, 0, 0, 0, 1, false)
                }
            } else {
                husk_xr_controller_pose_update(Int32(slot), timestamp,
                    0, 0, 0, 0, 0, 0, 1, false)
            }
        }
    }
}
