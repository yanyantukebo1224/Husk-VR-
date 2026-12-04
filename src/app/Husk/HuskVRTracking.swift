// SPDX-License-Identifier: GPL-2.0-or-later
import Foundation
import ARKit
import Vision
import SwiftUI
import simd

/// Host sensor provider. ARKit supplies world pose; Vision supplies hand landmarks.
/// Without a depth sensor, hand depth is estimated and must not be treated as metric.
@MainActor
final class HuskVRTracking: NSObject, ObservableObject {
 static let shared=HuskVRTracking()
 @Published private(set) var running=false
 @Published private(set) var status="Stopped"
 @Published private(set) var head=false
 @Published private(set) var left=false
 @Published private(set) var right=false
 private let session=ARSession()
 private let queue=DispatchQueue(label:"com.husk.vr.vision",qos:.userInteractive)
 private let request:VNDetectHumanHandPoseRequest = { let r=VNDetectHumanHandPoseRequest();r.maximumHandCount=2;return r }()
 private let names:[VNHumanHandPoseObservation.JointName]=[
  .wrist,.thumbCMC,.thumbMP,.thumbIP,.thumbTip,
  .indexMCP,.indexPIP,.indexDIP,.indexTip,
  .middleMCP,.middlePIP,.middleDIP,.middleTip,
  .ringMCP,.ringPIP,.ringDIP,.ringTip,
  .littleMCP,.littlePIP,.littleDIP,.littleTip
 ]
 private override init(){super.init();session.delegate=self}
 func start(){
  guard ARWorldTrackingConfiguration.isSupported else{status="ARKit world tracking unavailable";return}
  let c=ARWorldTrackingConfiguration();c.worldAlignment = .gravity;c.isLightEstimationEnabled=false
  session.run(c,options:[.resetTracking,.removeExistingAnchors]);_ = husk_xr_runtime_start()
  running=true;status="Starting tracking…"
 }
 func stop(){session.pause();husk_xr_tracking_reset();husk_xr_runtime_stop();running=false;head=false;left=false;right=false;status="Stopped"}
 private func consume(_ frame:ARFrame){
  let m=frame.camera.transform;let p=SIMD3<Float>(m.columns.3.x,m.columns.3.y,m.columns.3.z);let q=simd_quatf(m)
  let ts=UInt64(max(0,frame.timestamp)*1_000_000_000)
  husk_xr_tracking_publish_head(ts,p.x,p.y,p.z,q.imag.x,q.imag.y,q.imag.z,q.real)
  let normal: Bool
  if case .normal = frame.camera.trackingState { normal = true } else { normal = false }
  DispatchQueue.main.async{self.head=normal;self.status=normal ? "6DoF world tracking active":"ARKit tracking limited"}
  queue.async{[weak self] in
   guard let self else{return}
   do{let h=VNImageRequestHandler(cvPixelBuffer:frame.capturedImage,orientation:.up,options:[:]);try h.perform([self.request]);self.publishHands(self.request.results ?? [],frame:frame)}
   catch{husk_xr_tracking_set_hand_active(0,false);husk_xr_tracking_set_hand_active(1,false)}
  }
 }
 private func publishHands(_ observations:[VNHumanHandPoseObservation],frame:ARFrame){
  var found=[false,false];let camera=frame.camera;let k=camera.intrinsics;let size=camera.imageResolution
  let fx=k.columns.0.x,fy=k.columns.1.y,cx=k.columns.2.x,cy=k.columns.2.y
  let z:Float=0.48
  for o in observations{
   guard let wrist=try? o.recognizedPoint(.wrist),wrist.confidence>0.15 else{continue}
   let hand=o.chirality == .left ? 0:1;found[hand]=true
   for (i,n) in names.enumerated(){
    guard let v=try? o.recognizedPoint(n),v.confidence>0.10 else{
     husk_xr_tracking_publish_joint(Int32(hand),Int32(i),0,0,0,0,false);continue
    }
    let u=Float(v.location.x)*Float(size.width),y=(1-Float(v.location.y))*Float(size.height)
    let ray=SIMD4<Float>((u-cx)/fx*z,-(y-cy)/fy*z,-z,1)
    let w=camera.transform*ray
    husk_xr_tracking_publish_joint(Int32(hand),Int32(i),w.x,w.y,w.z,Float(v.confidence),true)
   }
  }
  husk_xr_tracking_set_hand_active(0,found[0]);husk_xr_tracking_set_hand_active(1,found[1])
  DispatchQueue.main.async{self.left=found[0];self.right=found[1]}
 }
}
extension HuskVRTracking:ARSessionDelegate{
 nonisolated func session(_ session:ARSession,didUpdate frame:ARFrame){Task{@MainActor [weak self] in self?.consume(frame)}}
 nonisolated func session(_ session:ARSession,cameraDidChangeTrackingState camera:ARCamera){Task{@MainActor [weak self] in if case .normal = camera.trackingState { self?.status="6DoF world tracking active" }
            else { self?.status="ARKit tracking limited" }}}
}
struct HuskVRHubView:View{
 @StateObject private var tracking=HuskVRTracking.shared
 var body:some View{
  Form{
   Section("HuskXR host sensors"){
    HStack{Text("Runtime");Spacer();Text(String(cString:husk_xr_runtime_version())).foregroundStyle(.secondary)}
    HStack{Text("Status");Spacer();Text(tracking.status).foregroundStyle(.secondary)}
    HStack{Text("Head 6DoF");Spacer();Text(tracking.head ? "Active":"Waiting").foregroundStyle(.secondary)}
    HStack{Text("Left hand");Spacer();Text(tracking.left ? "Detected":"Not detected").foregroundStyle(.secondary)}
    HStack{Text("Right hand");Spacer();Text(tracking.right ? "Detected":"Not detected").foregroundStyle(.secondary)}
    Button(tracking.running ? "Stop tracking":"Start tracking"){tracking.running ? tracking.stop():tracking.start()}
   }
   Section("Accuracy"){
    Text("Hand landmarks are 2D Vision detections projected onto a fixed-depth ray. This is a prototype input path, not accurate metric 3D finger tracking.")
     .font(.footnote).foregroundStyle(.secondary)
   }
   Section("QuestCraft"){
    Text("Not integrated yet. OpenXR ABI, stereo compositor, Android VR bridge and QuestCraft launch flow remain separate milestones.")
     .font(.footnote).foregroundStyle(.secondary)
   }
  }.navigationTitle("Husk VR").onDisappear { tracking.stop() }
 }
}
