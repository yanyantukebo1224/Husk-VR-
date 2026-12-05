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
 private let request:VNDetectHumanHandPoseRequest = {
  let r=VNDetectHumanHandPoseRequest()
  r.maximumHandCount=2
  return r
 }()
 private let names:[VNHumanHandPoseObservation.JointName]=[
  .wrist,.thumbCMC,.thumbMP,.thumbIP,.thumbTip,
  .indexMCP,.indexPIP,.indexDIP,.indexTip,
  .middleMCP,.middlePIP,.middleDIP,.middleTip,
  .ringMCP,.ringPIP,.ringDIP,.ringTip,
  .littleMCP,.littlePIP,.littleDIP,.littleTip
 ]
 private override init(){super.init();session.delegate=self}

 func start(){
  guard ARWorldTrackingConfiguration.isSupported else{
   status="ARKit world tracking unavailable"
   return
  }
  let config=ARWorldTrackingConfiguration()
  config.worldAlignment = .gravity
  config.isLightEstimationEnabled=false
  session.run(config,options:[.resetTracking,.removeExistingAnchors])
  _ = husk_xr_runtime_start()
  running=true
  status="Starting tracking…"
 }

 func stop(){
  session.pause()
  husk_xr_tracking_reset()
  husk_xr_runtime_stop()
  running=false
  head=false
  left=false
  right=false
  status="Stopped"
 }

 private func consume(_ frame:ARFrame){
  let transform=frame.camera.transform
  let position=SIMD3<Float>(transform.columns.3.x,transform.columns.3.y,transform.columns.3.z)
  let orientation=simd_quatf(transform)
  let timestamp=UInt64(max(0,frame.timestamp)*1_000_000_000)
  husk_xr_tracking_publish_head(timestamp,position.x,position.y,position.z,
                                 orientation.imag.x,orientation.imag.y,orientation.imag.z,orientation.real)
  let isNormal:Bool
  if case .normal = frame.camera.trackingState { isNormal=true } else { isNormal=false }
  DispatchQueue.main.async{
   self.head=isNormal
   self.status=isNormal ? "6DoF world tracking active":"ARKit tracking limited"
  }
  queue.async{[weak self] in
   guard let self else{return}
   do{
    let handler=VNImageRequestHandler(cvPixelBuffer:frame.capturedImage,orientation:.up,options:[:])
    try handler.perform([self.request])
    self.publishHands(self.request.results ?? [],frame:frame)
   }catch{
    husk_xr_tracking_begin_hand_frame()
    husk_xr_tracking_set_hand_active(0,false)
    husk_xr_tracking_set_hand_active(1,false)
   }
  }
 }

 /// Projects one Vision landmark into the current ARKit camera's world coordinates.
 /// The fixed 0.48 m depth is a fallback only; it is not a measured hand depth.
 private func worldPoint(_ point:VNRecognizedPoint,camera:ARCamera)->SIMD3<Float>{
  let intrinsics=camera.intrinsics
  let resolution=camera.imageResolution
  let fx=intrinsics.columns.0.x
  let fy=intrinsics.columns.1.y
  let cx=intrinsics.columns.2.x
  let cy=intrinsics.columns.2.y
  let depth:Float=0.48
  let u=Float(point.location.x)*Float(resolution.width)
  let y=(1-Float(point.location.y))*Float(resolution.height)
  let ray=SIMD4<Float>((u-cx)/fx*depth,-(y-cy)/fy*depth,-depth,1)
  let world=camera.transform*ray
  return SIMD3<Float>(world.x,world.y,world.z)
 }

 private func publish(_ point:SIMD3<Float>?,confidence:Float,hand:Int,joint:Int){
  guard let point else{
   husk_xr_tracking_publish_joint(Int32(hand),Int32(joint),0,0,0,0,false)
   return
  }
  husk_xr_tracking_publish_joint(Int32(hand),Int32(joint),point.x,point.y,point.z,
                                 confidence,true)
 }

 private func publishHands(_ observations:[VNHumanHandPoseObservation],frame:ARFrame){
  husk_xr_tracking_begin_hand_frame()
  var found=[false,false]
  let camera=frame.camera

  for observation in observations{
   guard let wrist=try? observation.recognizedPoint(.wrist),
         wrist.confidence>0.15 else{continue}
   let hand=observation.chirality == .left ? 0:1
   found[hand]=true

   var positions=[SIMD3<Float>?](repeating:nil,count:names.count)
   var confidence=[Float](repeating:0,count:names.count)
   for (index,name) in names.enumerated(){
    if let point=try? observation.recognizedPoint(name),point.confidence>0.10{
     positions[index]=worldPoint(point,camera:camera)
     confidence[index]=Float(point.confidence)
    }
   }

   // Wrist and thumb have a direct 1:1 mapping to the OpenXR joint order.
   publish(positions[0],confidence:confidence[0],hand:hand,joint:1)
   for i in 0..<4{
    publish(positions[i+1],confidence:confidence[i+1],hand:hand,joint:i+2)
   }

   // Vision exposes MCP/PIP/DIP/TIP for each long finger. OpenXR also has
   // metacarpal joints, which are interpolated between wrist and MCP.
   let fingers:[(vision:Int,metacarpal:Int,proximal:Int)]=[
    (5,6,7),(9,11,12),(13,16,17),(17,21,22)
   ]
   var palmPoints=[SIMD3<Float>]()
   if let wristPosition=positions[0]{palmPoints.append(wristPosition)}
   for finger in fingers{
    let mcp=positions[finger.vision]
    if let mcp{palmPoints.append(mcp)}
    let metacarpal:SIMD3<Float>?
    if let wristPosition=positions[0],let mcp{
     metacarpal=wristPosition+(mcp-wristPosition)*0.62
    }else{metacarpal=nil}
    let inferredConfidence=min(confidence[0],confidence[finger.vision])*0.65
    publish(metacarpal,confidence:inferredConfidence,hand:hand,joint:finger.metacarpal)
    publish(mcp,confidence:confidence[finger.vision],hand:hand,joint:finger.proximal)
    publish(positions[finger.vision+1],confidence:confidence[finger.vision+1],hand:hand,joint:finger.proximal+1)
    publish(positions[finger.vision+2],confidence:confidence[finger.vision+2],hand:hand,joint:finger.proximal+2)
    publish(positions[finger.vision+3],confidence:confidence[finger.vision+3],hand:hand,joint:finger.proximal+3)
   }

   // Palm is estimated from the detected wrist and MCP landmarks.
   if !palmPoints.isEmpty{
    let palm=palmPoints.reduce(SIMD3<Float>(repeating:0),+)/Float(palmPoints.count)
    publish(palm,confidence:0.45,hand:hand,joint:0)
   }else{
    publish(nil,confidence:0,hand:hand,joint:0)
   }
  }

  husk_xr_tracking_set_hand_active(0,found[0])
  husk_xr_tracking_set_hand_active(1,found[1])
  DispatchQueue.main.async{
   self.left=found[0]
   self.right=found[1]
  }
 }
}

extension HuskVRTracking:ARSessionDelegate{
 nonisolated func session(_ session:ARSession,didUpdate frame:ARFrame){
  Task{@MainActor [weak self] in self?.consume(frame)}
 }
 nonisolated func session(_ session:ARSession,cameraDidChangeTrackingState camera:ARCamera){
  Task{@MainActor [weak self] in
   if case .normal = camera.trackingState{
    self?.status="6DoF world tracking active"
   }else{
    self?.status="ARKit tracking limited"
   }
  }
 }
}

struct HuskVRHubView:View{
 @StateObject private var tracking=HuskVRTracking.shared
 @ObservedObject private var presentation=HuskXRPresentation.shared
 var body:some View{
  Form{
   Section("HuskXR host sensors"){
    HStack{Text("Runtime");Spacer();Text(String(cString:husk_xr_runtime_version())).foregroundStyle(.secondary)}
    HStack{Text("Status");Spacer();Text(tracking.status).foregroundStyle(.secondary)}
    HStack{Text("Head 6DoF");Spacer();Text(tracking.head ? "Active":"Waiting").foregroundStyle(.secondary)}
    HStack{Text("Left hand");Spacer();Text(tracking.left ? "Detected":"Not detected").foregroundStyle(.secondary)}
    HStack{Text("Right hand");Spacer();Text(tracking.right ? "Detected":"Not detected").foregroundStyle(.secondary)}
    Button(tracking.running ? "Stop tracking":"Start tracking"){
     tracking.running ? tracking.stop():tracking.start()
    }
   }
   Section("VR presentation"){
    Toggle("Immersive game UI",isOn:Binding(
     get:{presentation.isImmersive},
     set:{presentation.setImmersive($0)}
    ))
    Text("Hides Husk's game toolbar, performance labels, virtual pad and host overlays. Triple-tap with three fingers in the game to reveal the controls temporarily; turn this off from the revealed toolbar to restore the normal interface.")
     .font(.footnote).foregroundStyle(.secondary)
   }
   Section("Stereo rendering"){
    NavigationLink(destination: HuskXRStereoPreview()) {
     Label("Open stereo compositor preview", systemImage: "viewfinder")
    }
   }
   Section("Accuracy"){
    Text("The bridge uses the 26-joint OpenXR hand-joint ordering. Vision provides 21 2D landmarks; palm and metacarpal positions are estimated, and depth is projected to a fixed 0.48 m. This is not metric 3D finger tracking.")
     .font(.footnote).foregroundStyle(.secondary)
   }
   Section("QuestCraft"){
    Text("Not integrated yet. OpenXR loader ABI, stereo compositor, Android VR bridge and QuestCraft launch flow remain separate milestones.")
     .font(.footnote).foregroundStyle(.secondary)
   }
  }
  .navigationTitle("Husk VR")
  .onDisappear{tracking.stop()}
 }
}
