// SPDX-License-Identifier: GPL-2.0-or-later
import SwiftUI

/// Presentation policy shared by Husk's game surfaces.
/// This is deliberately separate from sensor tracking: starting ARKit for
/// diagnostics must not unexpectedly hide the app UI.
@MainActor
final class HuskXRPresentation: ObservableObject {
    static let shared = HuskXRPresentation()

    @Published private(set) var isImmersive = false

    private init() {}

    func setImmersive(_ enabled: Bool) {
        guard isImmersive != enabled else { return }
        isImmersive = enabled
        HuskLog.log("xr-ui", enabled
            ? "immersive presentation enabled; game chrome is hidden"
            : "immersive presentation disabled; game chrome restored")
    }

    func toggleImmersive() {
        setImmersive(!isImmersive)
    }
}
