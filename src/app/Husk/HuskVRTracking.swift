// SPDX-License-Identifier: GPL-2.0-or-later
import Foundation
import ARKit
import Vision
import SwiftUI
import simd

/// Host sensor provider. ARKit supplies world pose; Vision supplies hand landmarks.
/// Vision landmarks are projected into ARKit world space using palm-scale depth estimation; depth is approximate, not sensor-measured.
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
 private var lastPinchActive=[false,false]
 // ARKit can deliver 60 Hz frames; Vision hand pose is deliberately sampled at 30 Hz
 // so a slow inference never builds an unbounded queue of stale camera frames.
 private var lastVisionTimestamp:TimeInterval = 0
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
  // Prefer per-pixel depth on LiDAR-capable devices. iPhone models without
  // scene depth keep the explicitly marked palm-scale monocular fallback.
  if ARWorldTrackingConfiguration.supportsFrameSemantics(.smoothedSceneDepth) {
   config.frameSemantics.insert(.smoothedSceneDepth)
  }
  session.run(config,options:[.resetTracking,.removeExistingAnchors])
  _ = husk_xr_runtime_start()
  running=true
  status="Starting tracking…"
 }

 func stop(){
  session.pause()
  // Drain any in-flight Vision frame before clearing the shared C snapshot;
  // otherwise a late inference could republish stale hands after Stop.
  queue.sync { lastPinchActive=[false,false] }
  lastVisionTimestamp=0
  husk_xr_tracking_reset()
  husk_xr_runtime_stop()
  running=false
  head=false
  left=false
  right=false
  status="Stopped"
 }

 private func consume(_ frame:ARFrame){
  guard running else { return }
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
  guard frame.timestamp - lastVisionTimestamp >= (1.0 / 30.0) else { return }
  lastVisionTimestamp = frame.timestamp
  queue.async{[weak self] in
   guard let self else{return}
   do{
    let handler=VNImageRequestHandler(cvPixelBuffer:frame.capturedImage,orientation:.up,options:[:])
    try handler.perform([self.request])
    self.publishHands(self.request.results ?? [],frame:frame)
   }catch{
    husk_xr_tracking_begin_hand_frame()
    lastPinchActive=[false,false]
    husk_xr_tracking_publish_pinch(0,false,0,0,0,0,false)
    husk_xr_tracking_publish_pinch(1,false,0,0,0,0,false)
    // A failed Vision frame is a tracking loss, not a normal pinch release.
    // Cancel any in-progress grab so the next good frame cannot resume it.
    husk_xr_drag_update(0,false,0,0,0,false)
    husk_xr_drag_update(1,false,0,0,0,false)
    husk_xr_tracking_set_hand_active(0,false)
    husk_xr_tracking_set_hand_active(1,false)
   }
  }
 }

 /// Projects one Vision landmark into the current ARKit camera's world coordinates.
 /// Depth is estimated from apparent palm width with a conservative fallback; it is not sensor-measured or individually calibrated.
 private func worldPoint(_ point:VNRecognizedPoint,camera:ARCamera,depth:Float)->SIMD3<Float>{
  let intrinsics=camera.intrinsics
  let resolution=camera.imageResolution
  let fx=intrinsics.columns.0.x
  let fy=intrinsics.columns.1.y
  let cx=intrinsics.columns.2.x
  let cy=intrinsics.columns.2.y
  let u=Float(point.location.x)*Float(resolution.width)
  let y=(1-Float(point.location.y))*Float(resolution.height)
  let ray=SIMD4<Float>((u-cx)/fx*depth,-(y-cy)/fy*depth,-depth,1)
  let world=camera.transform*ray
  return SIMD3<Float>(world.x,world.y,world.z)
 }

 /// Palm width in source-image pixels. This is used for scale-normalized pinch
 /// detection so pinch hysteresis does not depend on the estimated metric depth.
 private func palmWidthPixels(_ observation:VNHumanHandPoseObservation,camera:ARCamera)->Float?{
  guard let index=try? observation.recognizedPoint(.indexMCP),
        let little=try? observation.recognizedPoint(.littleMCP),
        index.confidence>0.15,little.confidence>0.15 else{return nil}
  let resolution=camera.imageResolution
  let dx=Float(index.location.x-little.location.x)*Float(resolution.width)
  let dy=Float(index.location.y-little.location.y)*Float(resolution.height)
  return max(1,sqrt(dx*dx+dy*dy))
 }

 /// Approximate hand depth from apparent palm width. The 75 mm reference is a
 /// population-level starting point, not a per-user calibration; clamp extremes
 /// so brief landmark jitter cannot send the hand far through the scene.
 private func estimatedHandDepth(_ observation:VNHumanHandPoseObservation,camera:ARCamera)->Float{
  guard let palmWidth=palmWidthPixels(observation,camera:camera) else{return 0.48}
  let focalPixels=max(1,camera.intrinsics.columns.0.x)
  return min(1.20,max(0.25,focalPixels*0.075/palmWidth))
 }

 /// Clear only hand state; controller polling is independent and must survive
 /// a camera interruption or a Vision failure.
 private func invalidateHands(status message:String){
  queue.sync { lastPinchActive=[false,false] }
  husk_xr_tracking_begin_hand_frame()
  husk_xr_tracking_publish_pinch(0,false,0,0,0,0,false)
  husk_xr_tracking_publish_pinch(1,false,0,0,0,0,false)
  husk_xr_drag_update(0,false,0,0,0,false)
  husk_xr_drag_update(1,false,0,0,0,false)
  husk_xr_tracking_set_hand_active(0,false)
  husk_xr_tracking_set_hand_active(1,false)
  left=false
  right=false
  status=message
 }

 /// Read registered ARKit scene depth at a Vision landmark when the device
 /// supplies it. The iPhone 16e fallback remains monocular because it has no
 /// LiDAR depth sensor; this function never fabricates a measurement.
 private func measuredSceneDepth(_ point:VNRecognizedPoint,frame:ARFrame)->Float?{
  guard let map=frame.smoothedSceneDepth?.depthMap else{return nil}
  CVPixelBufferLockBaseAddress(map,.readOnly)
  defer{CVPixelBufferUnlockBaseAddress(map,.readOnly)}
  guard let base=CVPixelBufferGetBaseAddress(map) else{return nil}
  let width=CVPixelBufferGetWidth(map)
  let height=CVPixelBufferGetHeight(map)
  guard width>0,height>0 else{return nil}
  let x=min(width-1,max(0,Int(point.location.x*CGFloat(width))))
  let y=min(height-1,max(0,Int((1-point.location.y)*CGFloat(height))))
  let row=base.advanced(by:y*CVPixelBufferGetBytesPerRow(map))
    .assumingMemoryBound(to:Float32.self)
  let depth=row[x]
  guard depth.isFinite,depth>=0.15,depth<=3.0 else{return nil}
  return depth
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

   let handDepth=estimatedHandDepth(observation,camera:camera)
   var positions=[SIMD3<Float>?](repeating:nil,count:names.count)
   var confidence=[Float](repeating:0,count:names.count)
   for (index,name) in names.enumerated(){
    if let point=try? observation.recognizedPoint(name),point.confidence>0.10{
     let depth=measuredSceneDepth(point,frame:frame) ?? handDepth
     positions[index]=worldPoint(point,camera:camera,depth:depth)
     confidence[index]=Float(point.confidence)
    }
   }

   // Pinch is a separate interaction signal: Joy-Con polling remains active
   // and does not gate hand tracking. Hysteresis avoids rapid grab/release flicker.
   if let thumb=positions[4],let indexTip=positions[8],
      let thumbImage=try? observation.recognizedPoint(.thumbTip),
      let indexImage=try? observation.recognizedPoint(.indexTip),
      thumbImage.confidence>0.15,indexImage.confidence>0.15,
      let palmWidth=palmWidthPixels(observation,camera:camera) {
    // Compare fingertip distance to this hand's own palm width. A fixed
    // world-space threshold is misleading here because monocular depth is
    // estimated, and both tips currently share one depth estimate.
    let resolution=camera.imageResolution
    let dx=Float(thumbImage.location.x-indexImage.location.x)*Float(resolution.width)
    let dy=Float(thumbImage.location.y-indexImage.location.y)*Float(resolution.height)
    let pinchRatio=sqrt(dx*dx+dy*dy)/palmWidth
    let wasActive=lastPinchActive[hand]
    let pinchActive=wasActive ? pinchRatio<0.42 : pinchRatio<0.28
    lastPinchActive[hand]=pinchActive
    let strength=min(1,max(0,(0.55-pinchRatio)/0.40))
    let midpoint=(thumb+indexTip)*0.5
    husk_xr_tracking_publish_pinch(Int32(hand),pinchActive,strength,
                                   midpoint.x,midpoint.y,midpoint.z,true)
    husk_xr_drag_update(Int32(hand),pinchActive,midpoint.x,midpoint.y,midpoint.z,true)
   } else {
    lastPinchActive[hand]=false
    husk_xr_tracking_publish_pinch(Int32(hand),false,0,0,0,0,false)
    husk_xr_drag_update(Int32(hand),false,0,0,0,false)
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

  for hand in 0..<2 where !found[hand] {
   lastPinchActive[hand]=false
   husk_xr_tracking_publish_pinch(Int32(hand),false,0,0,0,0,false)
   husk_xr_drag_update(Int32(hand),false,0,0,0,false)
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
 nonisolated func sessionWasInterrupted(_ session:ARSession){
  Task{@MainActor [weak self] in
   self?.invalidateHands(status:"Camera interrupted — hand tracking paused")
  }
 }
 nonisolated func sessionInterruptionEnded(_ session:ARSession){
  Task{@MainActor [weak self] in
   self?.status="Camera resumed — reacquiring hands"
  }
 }
 nonisolated func session(_ session:ARSession,didFailWithError error:Error){
  let message=error.localizedDescription
  Task{@MainActor [weak self] in
   self?.invalidateHands(status:"ARKit error: \(message)")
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
    Text("Hides Husk's game toolbar, performance labels, virtual pad and host overlays. There is no emergency three-finger reveal gesture yet; disable immersive presentation from this settings screen when you return to the host UI.")
     .font(.footnote).foregroundStyle(.secondary)
   }
   Section("Stereo rendering"){
    NavigationLink(destination: HuskXRStereoPreview()) {
     Label("Open stereo compositor preview", systemImage: "viewfinder")
    }
   }
   Section("Accuracy"){
    Text("The OpenXR bridge exposes 26 joint positions from 21 Vision landmarks. Palm/metacarpal positions and depth are estimated. Bone-axis rotations are estimated from adjacent landmarks and are approximate; rotation around each bone axis remains ambiguous because Vision does not measure full 3D joint orientation. Pinch uses thumb/index tip distance with hysteresis. This is approximate 3D hand tracking, not calibrated metric tracking.")
     .font(.footnote).foregroundStyle(.secondary)
   }
   Section("QuestCraft"){
    Text("The GLES runtime, hand-joint position extension and basic OpenXR actions are implemented. Joy-Con buttons/sticks/triggers can feed actions alongside pinch input. Joy-Con pose fusion uses visible-hand position plus controller motion attitude where iOS exposes it. Controller offset calibration, haptics, guest drag wiring, full-screen stereo presentation, and QuestCraft/HandPhysicsLab compatibility are not yet verified.")
     .font(.footnote).foregroundStyle(.secondary)
   }
  }
  .navigationTitle("Husk VR")
  .onDisappear{tracking.stop()}
 }
}
