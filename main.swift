import Cocoa
import AVFoundation
let styles=["Freestyle","Shuffle","Jump","Groove","Dab"]
func dabStep(_ beat:Double)->(Int,Bool){
 let slot=Int(max(0,beat)*4)%16
 return ([0,0,0,0,1,2,2,1][slot%8],slot<5 || slot==15)
}
struct Nap {
 var next:Double?
 mutating func progress(_ now:Double,_ visible:Bool)->Double? {
  guard visible else {next=nil;return nil}
  guard let start=next else {next=now+Double.random(in:8...14);return nil}
  if now<start {return nil}
  if now>=start+3 {next=now+Double.random(in:12...30);return nil}
  return (now-start)/3
 }
}

// Sample bass energy every 10 ms; align a repeating grid to kick attacks.
struct Grid {
 var spectra=[[Double]]()
 var period = 0.5, offset = 0.0
 var drops=[Double](),peak=0.01
 func strength(_ t:Double)->Double {
  let i=min(energy.count-1,max(0,Int(t*100)))
  let section=energy[max(0,i-9)...min(energy.count-1,i+3)]
  return min(1,section.reduce(0,+)/Double(section.count)/peak)
 }
 mutating func plan(){
  let n=energy.count;guard n>500 else{return}
  peak=max(0.001,energy.sorted()[n*85/100]);var sums=[0.0]
  for e in energy {sums.append(sums.last!+e)}
  var candidates=[(Double,Double)]()
  for i in 200..<(n-200) {
   let after=(sums[i+190]-sums[i])/190/peak,before=(sums[i]-sums[i-190])/190/peak
   let rise=after-before
   if after>0.59 && rise>0.28 && energy[i]>peak*0.67 {
    let attack=(sums[i+9]-sums[i]-sums[i]+sums[i-9])/9/peak
    candidates.append((rise+0.13*attack,Double(i)/100))
   }
  }
  for (_,t) in candidates.sorted(by:{$0.0>$1.0}) where drops.allSatisfy({abs(t-$0)>5}) {drops.append(t)}
  drops.sort()
 }
 var energy = [Double]()
 init(_ url: URL) throws {
  let f = try AVAudioFile(forReading:url)
  let n = UInt32(f.processingFormat.sampleRate / 100)
  let b = AVAudioPCMBuffer(pcmFormat:f.processingFormat,frameCapacity:n)!
  let spectrum=Spectrum(rate:f.processingFormat.sampleRate)
  var low = 0.0, prev = 0.0, attacks = [Double]()
  while f.framePosition < f.length {
   try f.read(into:b)
   if b.frameLength == 0 { break }
   var sum = 0.0
   for i in 0..<Int(b.frameLength) {
    spectrum.feed(Double(b.floatChannelData![0][i]))
    low += 0.018 * (Double(b.floatChannelData![0][i]) - low)
    sum += low*low
   }
   let e = sqrt(sum/Double(n))
   if energy.count%3==0 {spectra.append(spectrum.bands)}
   energy.append(e); attacks.append(max(0,e-prev)); prev=e

  }
  plan();attacks=Array(attacks.prefix(9000))
  var best = 0.0
  for k in 900...1800 {
   let p = 60000.0/Double(k)
   var bins = [Double](repeating:0,count:32)
   for i in attacks.indices { bins[Int(Double(i)/p*32)%32] += attacks[i] }
   for i in bins.indices {
    let score = bins[i]+bins[(i+31)%32]+bins[(i+1)%32]
    if score > best { best=score; period=p/100; offset=period*Double(i)/32 }
   }
  }
 }
}
// Each row spans eight beats at two slots per beat. Repeated keys are holds.
let combos=[
 [1,8,9,11,8,10,10,9,1,11,8,9,22,3,23,24],
 [8,9,1,8,11,9,10,10,8,11,1,9,8,10,9,0],
 [11,1,9,8,10,10,8,9,11,1,8,9,10,8,1,7],
 [8,9,11,1,22,3,23,24,18,18,7,0,11,1,8,9],
 [19,20,21,7,8,9,10,10,1,11,15,16,4,17,5,5],
 [11,1,8,9,18,18,7,0,22,3,23,24,19,19,1,8],
 [15,16,4,17,5,5,1,0,15,15,16,17,5,7,18,19],
 [1,15,16,4,17,5,5,0,11,15,16,16,17,5,1,0],
 [15,4,17,5,1,8,15,16,4,17,5,0,15,16,17,5],
 [18,18,19,20,21,20,19,7,18,19,21,20,22,3,23,24],
 [20,21,19,18,7,7,20,18,19,21,18,20,19,18,21,0],
 [19,21,18,7,20,19,21,18,22,3,23,24,20,21,19,7]]
let freestyle=[0,10,3,6,2,9,5,11,7,1,4,8]
func keyIndex(_ beat:Double,_ style:Int,_ power:Double,_ impact:Double,_ lead:Bool)->Int {
 if style>=2 && power>=0.04 {
  switch style {
  case 2:return [15,16,4,17,5,5,0,0][Int(beat*2)%8]
  case 3:return [0,18,18,0,7,7,0,18][Int(beat)%8]
  case 4:return dabStep(beat).0==0 ? 19:0
  default:break
  }
 }
 if lead {return 15}
 if impact>0 {return [25,16,4,17,26,5,27,27,22,3,23,24][min(11,Int(beat*3))]}
 if power<0.04 {return 0}
 if power<0.25 {return [0,6,0,7][Int(beat/2)%4]}
 if power<0.44 {return [6,7,18,19,0,8,9,7][Int(beat)%8]}
 let bar=Int(beat/8),slot=Int(beat*2)%16
 let row=style==0 ? freestyle[bar%freestyle.count] : (style-1)*3+bar%3
 return combos[row][slot]
}
import CoreAudio
final class Live {
 var bands=Array(repeating:0.0,count:21)
 var tap:UInt32=0, device:UInt32=0, proc:AudioDeviceIOProcID?
 var anchor=0.0,base=0.0,rate=2.0
 func clock(_ t:Double)->Double {base+(t-anchor)*rate}
 var drive=0.0,drop = -100.0,peak=0.001,slow=0.0,previous=0.0
 var last = -100.0, kick = -100.0, period=0.5, level=0.0, avg=0.0, count=0
 var now:Double {ProcessInfo.processInfo.systemUptime}
 var active:Bool {now-last<2.6}
 func sample(_ volume:Double,_ bass:Double){
  let t=now
  if volume>0.0005 {last=t}
  level=max(level*0.9,min(1,volume*6));avg=avg*0.94+bass*0.06
  let dt=min(0.1,max(0.001,t-previous));previous=t
  peak=max(bass,peak*exp(-dt/8),0.001)
  let ratio=bass/peak
  drive+=(ratio-drive)*(1-exp(-dt/(ratio>drive ? 0.03:0.12)))
  if slow<0.36 && drive>0.52 && t-drop>3 && count>3 {drop=t}
  slow+=(drive-slow)*(1-exp(-dt/1.5))
  if t-last>0.32 {drop = -100}
  let d=t-kick
  if bass>max(0.002,avg*1.4) && d>0.285 {
   let phase=clock(t);base=count==0 || t-drop<0.06 ? 0:phase;anchor=t
   if d<0.72 && abs(d-period)<0.19 {period=period*0.78+d*0.22}
   rate=(1+max(-0.18,min(0.18,(base.rounded()-base)*0.65)))/period;kick=t;count+=1
  }
 }
 func start()->OSStatus {
  let desc=CATapDescription(stereoGlobalTapButExcludeProcesses:[]);desc.isPrivate=true;desc.name="Dancer";desc.muteBehavior = .unmuted
  var err=AudioHardwareCreateProcessTap(desc,&tap);if err != 0{return err}
  let info:[String:Any]=[kAudioAggregateDeviceNameKey:"Dancer",kAudioAggregateDeviceUIDKey:UUID().uuidString,kAudioAggregateDeviceIsPrivateKey:true,kAudioAggregateDeviceTapAutoStartKey:true,kAudioAggregateDeviceTapListKey:[[kAudioSubTapUIDKey:desc.uuid.uuidString]]]
  err=AudioHardwareCreateAggregateDevice(info as CFDictionary,&device);if err != 0{return err}
  var format=AudioStreamBasicDescription(),size=UInt32(MemoryLayout<AudioStreamBasicDescription>.size)
  var address=AudioObjectPropertyAddress(mSelector:kAudioTapPropertyFormat,mScope:kAudioObjectPropertyScopeGlobal,mElement:kAudioObjectPropertyElementMain)
  _=AudioObjectGetPropertyData(tap,&address,0,nil,&size,&format)
  let analyzer=Spectrum(rate:format.mSampleRate>0 ? format.mSampleRate:48000)
  err=AudioDeviceCreateIOProcIDWithBlock(&proc,device,DispatchQueue(label:"beat")){[weak self] _,input,_,_,_ in
   let b=input.pointee.mBuffers;let n=Int(b.mDataByteSize)/4
   guard n>0,let a=b.mData?.assumingMemoryBound(to:Float.self) else{return}
   for i in stride(from:0,to:n,by:max(1,Int(b.mNumberChannels))){analyzer.feed(Double(a[i]))}
   let bands=analyzer.bands
   var sum=0.0,low=0.0,bass=0.0
   for i in 0..<n {let x=Double(a[i]);sum+=x*x;low+=0.012*(x-low);bass+=low*low}
   let v=sqrt(sum/Double(n)),l=sqrt(bass/Double(n));DispatchQueue.main.async{[weak self] in self?.bands=bands;self?.sample(v,l)}
  };if err != 0{return err};return AudioDeviceStart(device,proc)
 }
 deinit {if let id=proc {AudioDeviceStop(device,id);AudioDeviceDestroyIOProcID(device,id)};if device != 0 {AudioHardwareDestroyAggregateDevice(device)};if tap != 0 {AudioHardwareDestroyProcessTap(tap)}}
}
extension NSScreen {
 var dancerArea:NSRect {var area=frame;area.size.height=visibleFrame.maxY-frame.minY;return area}
}
class Stage:NSView {
 var player:AVAudioPlayer?, grid:Grid?, hover=false, loading=false, ticket=0
 let prefs=UserDefaults.standard
 lazy var status=NSStatusBar.system.statusItem(withLength:NSStatusItem.variableLength)
 weak var primary:Stage?
 var root:Stage {primary ?? self}
 var guests=[NSPanel]()
 var skins=[Skin]()
 let fxPanel=NSPanel(contentRect:NSRect(x:0,y:0,width:510,height:444),styleMask:[.titled,.closable,.utilityWindow],backing:.buffered,defer:false)
 var fxButtons=[NSButton](),lastFX=0.0
 @objc func effectPicked(_ sender:NSPopUpButton){chooseEffect(sender.indexOfSelectedItem)}
 @objc func fxChosen(_ b:NSButton){chooseEffect(b.tag);fxPanel.orderOut(nil)}
 func chooseEffect(_ index:Int){prefs.set(index,forKey:"Effect");apply();refreshIfOpen()}
 @objc func showFX(){
  fxPanel.isReleasedWhenClosed=false;fxPanel.hidesOnDeactivate=false;fxPanel.level = .statusBar;fxPanel.title="Visualizer · All dancers";fxPanel.collectionBehavior=[.canJoinAllSpaces,.fullScreenAuxiliary]
  if fxButtons.isEmpty {
   for i in effects.indices {
    let card=NSButton(title:effects[i],target:self,action:#selector(fxChosen(_:)));card.tag=i;card.frame=NSRect(x:10+i%3*166,y:336-i/3*108,width:157,height:100);card.isBordered=false;card.imagePosition = .imageAbove;fxButtons.append(card);fxPanel.contentView?.addSubview(card)
   }
  }
  if !fxPanel.isVisible {fxPanel.center()};fxPanel.makeKeyAndOrderFront(nil);animateFX(0)
 }
 func animateFX(_ t:Double){
  let tint=color
  for b in fxButtons {
   let i=b.tag;b.title=(i==val("Effect") ? "✓ ":"")+effects[i]
   let img=NSImage(size:NSSize(width:152,height:76));img.lockFocus()
   let ctx=NSGraphicsContext.current!.cgContext;NSColor(calibratedWhite:0.09,alpha:1).setFill();NSBezierPath(roundedRect:NSRect(x:0,y:0,width:152,height:76),xRadius:9,yRadius:9).fill()
   ctx.translateBy(x:76,y:6);ctx.scaleBy(x:2,y:2)
   paintFX(ctx,i,tint,t*2,0.48+0.32*cos(4*t),0.1,true)
   img.unlockFocus();b.image=img
  }
 }
 var meter=Array(repeating:0.0,count:22),meterTime = -1.0
 func paintFX(_ ctx:CGContext,_ effect:Int,_ tint:NSColor,_ beat:Double,_ level:Double,_ impact:Double,_ demo:Bool){
  guard effect>0 else{return}
  let pulse=exp(-5*(beat-floor(beat)))
  let r=Double(10+val("Radius")*3)+level*2+pulse
  ctx.saveGState();defer{ctx.restoreGState()};ctx.translateBy(x:0,y:16);ctx.setLineCap(.round)
  if effect==8 {
   let t=previewTime ?? ProcessInfo.processInfo.systemUptime
   var bands=root.live?.bands
   if let g=root.grid,root.live==nil,!g.spectra.isEmpty {
    let time=previewTime ?? root.player?.currentTime ?? 0
    bands=g.spectra[min(g.spectra.count-1,max(0,Int(time/0.03)))]
   }
   let dt=min(0.2,max(0,t-meterTime));if !demo {meterTime=t}
   let step=r*2.65/21
   for i in 0..<21 {
    let x=Double(i-10)*step
    let target=bands?[i] ?? 0
    if !demo {meter[i]=max(target,meter[i]*exp(-8*dt))}
    let energy=demo ? 0.48+0.28*sin(beat*4+Double(i)*1.7)+0.18*cos(beat-Double(i)*0.83):meter[i]
    let height=0.5+r*1.72*energy
    ctx.setStrokeColor(tint.withAlphaComponent(0.49).cgColor);ctx.setLineWidth(step*0.62);ctx.move(to:CGPoint(x:x,y:-14));ctx.addLine(to:CGPoint(x:x,y:height-14));ctx.strokePath()
    ctx.setFillColor(NSColor.white.withAlphaComponent(0.61).cgColor);ctx.fill(CGRect(x:x-step*0.29,y:height-12.9,width:step*0.58,height:0.32))
   };return
  }
  if effect==9 {
   for i in 0..<40 {let z=Double(i),age=(beat*0.16+z*0.618).truncatingRemainder(dividingBy:1);let size=(0.18+0.35*level+0.16*cos(z))*sin(age * .pi);let x=r*(sin(z*13)+0.18*cos(beat+z)),y=r*2*(age-0.5);ctx.setFillColor(tint.withAlphaComponent(0.9*sin(.pi*age)).cgColor);ctx.fillEllipse(in:CGRect(x:x-size,y:y-size,width:size*2,height:size*2))};return
  }
  if effect==10 {
   for i in 0..<6 {let u=(beat/4+Double(i)/6).truncatingRemainder(dividingBy:1);ctx.saveGState();ctx.rotate(by:u*1.6+beat*0.3);let a=r*u;ctx.setStrokeColor(tint.withAlphaComponent(sin(u * .pi)).cgColor);ctx.setLineWidth(0.13+0.25*pulse);ctx.stroke(CGRect(x:-a,y:-a,width:2*a,height:2*a));ctx.restoreGState()};return
  }
  if effect==11 {
   for i in 0..<72 {let u=Double(i)/71,x=r*2.5*(u-0.5),y=sin(u*8+beat*2)*r*0.45,h=cos(u*10+beat)*r*(0.26+0.3*level);ctx.setStrokeColor(tint.withAlphaComponent(0.6+0.3*sin(u*12+beat)).cgColor);ctx.setLineWidth(0.28);ctx.move(to:CGPoint(x:x,y:y-h));ctx.addLine(to:CGPoint(x:x,y:y+h));ctx.strokePath()};return
  }
    let gradient=CGGradient(colorsSpace:CGColorSpaceCreateDeviceRGB(),colors:[tint.withAlphaComponent(0.45+0.2*pulse).cgColor,tint.withAlphaComponent(0).cgColor] as CFArray,locations:nil)!
    ctx.drawRadialGradient(gradient,startCenter:.zero,startRadius:0,endCenter:.zero,endRadius:r*1.2,options:[])
    for j in 0..<3 {
     let k=Double(j);ctx.setStrokeColor(tint.blended(withFraction:k*0.24,of:.white)!.withAlphaComponent(0.8-k*0.2).cgColor);ctx.setLineWidth(0.38-k*0.1);ctx.beginPath()
     for i in 0...144 {
      let u=Double(i)/144,a=u*2*Double.pi,w=sin(3*a+beat*3+k)+cos(5*a-beat*2+k)
      let radius=r-1-k+w*(0.6+level+pulse)
      var point=CGPoint(x:radius*cos(a),y:radius*sin(a))
      if effect==7 {
       let t=Double(Int(beat*9));let jitter=sin(49*a+t+3*k)*cos(14*a-t)
       let d=r*(0.72+0.09*k+0.17*jitter+0.14*impact)
       point=CGPoint(x:d*cos(a),y:d*sin(a));ctx.setLineWidth(0.12+0.24*pulse+impact*0.24)
      }
      if effect==4 {let theta=k*1.047+beat*0.28;let x=r*cos(a),y=r*(0.24+0.12*pulse)*sin(a);point=CGPoint(x:x*cos(theta)-y*sin(theta),y:x*sin(theta)+y*cos(theta))}
      if effect==5 {let d=r*(0.68+0.26*cos(6*a+beat*1.5+k*0.42)+0.05*pulse);point=CGPoint(x:d*cos(a),y:d*sin(a))}
      if effect==6 {let age=(beat/2+k/3).truncatingRemainder(dividingBy:1);let d=r*(0.28+age);ctx.setStrokeColor(tint.withAlphaComponent(1-age).cgColor);point=CGPoint(x:d*cos(a),y:d*sin(a))}
      if effect==1 {point=CGPoint(x:(u-0.5)*r*2.7,y:w*(2+level*4+pulse*2)*sin(u * .pi))}
      if effect==3 {if i%3 != 0 {continue};let z=a+beat*0.6;let d=radius*(0.8+0.22*cos(17*a+k+beat));ctx.move(to:CGPoint(x:d*cos(z),y:d*sin(z)));point=CGPoint(x:(d+1+pulse*2)*cos(z),y:(d+1+pulse*2)*sin(z))}
      if i==0 && effect != 3 {ctx.move(to:point)}else{ctx.addLine(to:point)}
     };ctx.strokePath()
  }
 }
 var focusUntil=0.0
 var draggingFrom:NSPoint?
 var dancers:[Stage] {[root]+root.guests.compactMap{$0.contentView as? Stage}}
 var flashing:Bool {ProcessInfo.processInfo.systemUptime<focusUntil}
 func flash(){focusUntil=ProcessInfo.processInfo.systemUptime+1.25;lastPaint=0;tick();window?.orderFrontRegardless()}
 func place(_ origin:NSPoint,on screen:NSScreen?=nil){
  guard let win=window,let display=screen ?? win.screen ?? NSScreen.main else{return}
  let f=display.dancerArea
  let width=min(f.width,win.frame.width),height=min(f.height,win.frame.height)
  let x=min(max(origin.x,f.minX),f.maxX-width),y=min(max(origin.y,f.minY),f.maxY-height)
  let frame=NSRect(x:x,y:y,width:width,height:height)
  if frame != win.frame {win.setFrame(frame,display:true)}
 }
 @objc func snap(){if let win=window {place(win.frame.origin)}}
 @objc func centerDancer(){
  guard let panel=window,let screen=panel.screen ?? settings.screen ?? NSScreen.main else{return}
  let f=screen.dancerArea;place(NSPoint(x:f.midX-panel.frame.width/2,y:f.midY-panel.frame.height/2),on:screen);flash()
 }
 @objc func switchDancer(_ sender:NSPopUpButton){
  guard let target=dancers.first(where:{$0.dancerID==sender.selectedItem?.tag}) else {refresh();return}
  target.showSettings()
 }
 override func mouseDragged(with event:NSEvent){
  guard let start=draggingFrom else{return};let mouse=NSEvent.mouseLocation
  place(NSPoint(x:mouse.x-start.x,y:mouse.y-start.y),on:NSScreen.screens.first{$0.frame.contains(mouse)})
 }
 override func mouseUp(with event:NSEvent){draggingFrom=nil;snap()}
 var dancerID=0, nextID=1
 var role:String {primary==nil ? "Main":"Extra #\(dancerID)"}
 var mirrored=false
 @objc func mirror(){mirrored.toggle();if primary==nil {prefs.set(mirrored,forKey:"MirrorMain")};needsDisplay=true;refreshIfOpen()}
 func refreshIfOpen(){if settings.isVisible {refresh()}}
 let gallery=NSPanel(contentRect:NSRect(x:0,y:0,width:472,height:420),styleMask:[.titled,.closable,.utilityWindow],backing:.buffered,defer:false)
 var cards=[NSButton](),cardTime=0.0,hasPlayed=false
 var playlist:[String] {prefs.stringArray(forKey:"Lineup") ?? []}
 var favorites:[String] {prefs.stringArray(forKey:"Stars") ?? []}
 func advance(){
  let ids=playlist.compactMap{name in root.skins.firstIndex{$0.name==name}}
  guard !ids.isEmpty else{return}
  selected=ids[((ids.firstIndex(of:selected) ?? -1)+1)%ids.count]
  if primary==nil {prefs.set(selected,forKey:"Suit")};refreshIfOpen()
 }
 @objc func rotateList(_ sender:NSButton){prefs.set(sender.state == .on,forKey:"RotateTracks")}
 @objc func cardAction(_ b:NSButton){
  if let key=b.identifier?.rawValue,["Stars","Lineup"].contains(key) {let name=root.skins[b.tag].name;var list=prefs.stringArray(forKey:key) ?? [];if list.contains(name){list.removeAll{$0==name}}else{list.append(name)};prefs.set(list,forKey:key)}
  else {selected=b.tag;if primary==nil {prefs.set(selected,forKey:"Suit")};refreshIfOpen()}
  showGallery()
 }
 @objc func showGallery(){
  gallery.title="Character gallery · \(role)";gallery.isReleasedWhenClosed=false;gallery.hidesOnDeactivate=false;gallery.level = .statusBar;gallery.collectionBehavior=[.canJoinAllSpaces,.fullScreenAuxiliary]
  let view=gallery.contentView!;view.subviews.forEach{$0.removeFromSuperview()};cards=[]
  let rotate=NSButton(checkboxWithTitle:"Cycle lineup on each new audio file",target:self,action:#selector(rotateList(_:)));rotate.frame=NSRect(x:16,y:12,width:320,height:24);rotate.state=prefs.bool(forKey:"RotateTracks") ? .on:.off;view.addSubview(rotate)
  let next=NSButton(title:"Next",target:self,action:#selector(nextSkin));next.frame=NSRect(x:351,y:10,width:100,height:28);view.addSubview(next)
  let scroll=NSScrollView(frame:NSRect(x:0,y:44,width:472,height:374));scroll.hasVerticalScroller=true;scroll.drawsBackground=false;view.addSubview(scroll)
  let star=Set(favorites),indices=root.skins.indices.sorted{star.contains(root.skins[$0].name) && !star.contains(root.skins[$1].name)}
  let h=max(374,((indices.count+2)/3)*184);let canvas=NSView(frame:NSRect(x:0,y:0,width:448,height:h));scroll.documentView=canvas
  for (i,id) in indices.enumerated(){
   let x=10+(i%3)*149,y=h-180-(i/3)*184,skin=root.skins[id]
   func add(_ name:String,_ rect:NSRect,_ key:String?=nil)->NSButton {
    let b=NSButton(title:name,target:self,action:#selector(cardAction(_:)));b.tag=id;b.frame=rect;b.controlSize = .small;b.toolTip=skin.name;if let key=key {b.identifier=NSUserInterfaceItemIdentifier(key)};canvas.addSubview(b);return b
   }
   let card=add((id==selected ? "✓ ":"")+skin.name,NSRect(x:x,y:y+30,width:140,height:145));card.isBordered=false;card.imagePosition = .imageAbove;card.imageScaling = .scaleProportionallyUpOrDown;card.image=skin.frames.first;cards.append(card)
   _=add(star.contains(skin.name) ? "★":"☆",NSRect(x:x,y:y,width:44,height:25),"Stars")
   _=add(playlist.firstIndex(of:skin.name).map{"Lineup #\($0+1)"} ?? "+ Lineup",NSRect(x:x+44,y:y,width:96,height:25),"Lineup")
  }
  canvas.scroll(NSPoint(x:0,y:h-374));if !gallery.isVisible {gallery.center()};gallery.makeKeyAndOrderFront(nil)
 }
 @objc func nextSkin(){advance();showGallery()}
 var selected=0
 var packURLs=[URL]()
 let sampler=PaletteSampler(), updater=Updates()
 let updateButton=NSButton(title:"Check for updates",target:nil,action:nil)
 var nap=Nap(),zz:Double?
 var lastRare = -100.0, rareStart = -10.0
 var lastPaint=0.0
 var lastPreview=0.0
 var preview=NSImageView()
 var current:Skin? {root.skins.indices.contains(selected) ? root.skins[selected]:nil}
 var music:Bool {root.live?.active ?? (root.player?.isPlaying == true)}
 var shown:Bool {val("Hidden")==0 && (music || val("Idle") != 0)}
 var color:NSColor {
  if val("Light")==1 {return sampler.rainbow(time:previewTime ?? ProcessInfo.processInfo.systemUptime,speed:prefs.double(forKey:"Speed"))}

  return tone
 }
 @objc func changeSpeed(_ slider:NSSlider){prefs.set(slider.doubleValue,forKey:"Speed");slider.toolTip="\(Int(120-slider.doubleValue*110)) seconds per cycle"}
 @objc func chooseSkin(_ picker:NSPopUpButton){selected=picker.indexOfSelectedItem;if primary==nil {prefs.set(selected,forKey:"Suit")};lastPreview=0;refreshIfOpen()}
 @objc func checkUpdate(){updater.check(updateButton)}
 @objc func addPack(){let p=NSOpenPanel();p.canChooseDirectories=true;p.canChooseFiles=false;if p.runModal() == .OK,let url=p.url {install(url)}}
 func install(_ url:URL){
  do {
   let pack=try Packs.load(url)
   guard !root.packURLs.contains(url),Set(pack.map{$0.name}).isDisjoint(with:Set(root.skins.map{$0.name})) else {throw NSError(domain:"BeatBuddy",code:2,userInfo:[NSLocalizedDescriptionKey:"This pack or skin name is already loaded."])}
   selected=root.skins.count;root.skins+=pack;root.packURLs.append(url);prefs.set(root.packURLs.map{$0.path},forKey:"Packs");if primary==nil {prefs.set(selected,forKey:"Suit")};if settings.isVisible {refresh()}
  } catch {NSAlert(error:error).runModal()}
 }
 @objc func spawn(){
  let guest=Stage();guest.primary=root;guest.dancerID=root.nextID;root.nextID+=1;guest.selected=selected
  let rect=(window?.screen ?? NSScreen.main)!.dancerArea
  let panel=NSPanel(contentRect:NSRect(x:0,y:0,width:168,height:144),styleMask:[.borderless,.nonactivatingPanel],backing:.buffered,defer:false)
  panel.isOpaque=false;panel.backgroundColor = .clear;panel.hasShadow=false;panel.hidesOnDeactivate=false;panel.contentView=guest
  root.guests.append(panel);guest.registerForDraggedTypes([.fileURL]);guest.apply()
  let step=panel.frame.width*0.72,cols=max(1,Int((rect.width-panel.frame.width)/step)+1),n=root.guests.count-1
  panel.setFrameOrigin(NSPoint(x:rect.minX+CGFloat(n%cols)*step,y:min(rect.maxY-panel.frame.height,rect.minY+CGFloat(n/cols)*panel.frame.height*0.9)))
  guest.snap();if !CommandLine.arguments.contains("--check-ui") {guest.showSettings()}
 }
 @objc func dismissGuest(){
  let reopen=primary != nil && settings.isVisible
  if primary==nil {for p in guests {(p.contentView as? Stage)?.fxPanel.orderOut(nil);(p.contentView as? Stage)?.gallery.orderOut(nil);(p.contentView as? Stage)?.settings.orderOut(nil);p.orderOut(nil)};guests.removeAll()}
  else {settings.orderOut(nil);gallery.orderOut(nil);window?.orderOut(nil);root.guests.removeAll{$0.contentView===self}}
  fxPanel.orderOut(nil);if reopen {root.showSettings()} else {for d in dancers {d.refreshIfOpen()}}
 }
 @objc func screensChanged(){for d in dancers {d.snap()}}
 func controls(_ v:NSView){
  func button(_ title:String,_ action:Selector)->NSButton {
   let b=NSButton(title:title,target:self,action:action);b.controlSize = .small;return b
  }
  func row(_ fields:[NSView],_ widths:[CGFloat],_ x:CGFloat,_ y:CGFloat){
   var left=x
   for (field,width) in zip(fields,widths){field.frame=NSRect(x:left,y:y,width:width,height:27);v.addSubview(field);left+=width+10}
  }
  let target=NSPopUpButton();target.identifier=NSUserInterfaceItemIdentifier("currentDancer")
  for d in dancers {target.addItem(withTitle:"\(d.role) · \(d.current?.name ?? "No pack")");target.lastItem?.tag=d.dancerID}
  target.selectItem(withTag:dancerID);target.target=self;target.action=#selector(switchDancer(_:))
  row([target,button("Center",#selector(centerDancer))],[280,88],16,623)
  let picker=NSPopUpButton();picker.addItems(withTitles:root.skins.map{$0.name});if current != nil {picker.selectItem(at:selected)};picker.target=self;picker.action=#selector(chooseSkin(_:))
  preview=NSImageView(frame:NSRect(x:9,y:544,width:62,height:67));preview.image=current?.frames.first;v.addSubview(preview)
  row([picker,button("Gallery",#selector(showGallery)),button("+ Pack",#selector(addPack))],[157,76,71],79,583)
  row([button("+ Dancer",#selector(spawn)),button(mirrored ? "✓ Mirror":"Mirror",#selector(mirror)),button(primary==nil ? "Clear extras":"Remove dancer",#selector(dismissGuest))],[94,82,128],79,547)
  if primary==nil {updateButton.frame=NSRect(x:209,y:4,width:187,height:26);v.addSubview(updateButton)}
  let slider=NSSlider(value:prefs.double(forKey:"Speed"),minValue:0,maxValue:1,target:self,action:#selector(changeSpeed(_:)));slider.frame=NSRect(x:116,y:190,width:286,height:23);slider.isEnabled=val("Light")==1;v.addSubview(slider)
  let caption=NSTextField(labelWithString:"Cycle speed");caption.frame=NSRect(x:16,y:190,width:96,height:20);v.addSubview(caption)
 }

 var previewTime:Double?
 let settings=NSPanel(contentRect:NSRect(x:0,y:0,width:418,height:690),styleMask:[.titled,.closable,.utilityWindow],backing:.buffered,defer:false)
 @objc func showSettings(){
  settings.setContentSize(NSSize(width:418,height:min(690,(NSScreen.main?.visibleFrame.height ?? 800)-48)))
  settings.title="BeatBuddy · \(role)";settings.isReleasedWhenClosed=false;settings.hidesOnDeactivate=false;settings.level = .statusBar;settings.collectionBehavior=[.canJoinAllSpaces,.fullScreenAuxiliary]
  if let previous=dancers.first(where:{$0 !== self && $0.settings.isVisible}) {settings.setFrameOrigin(previous.settings.frame.origin);previous.settings.orderOut(nil);previous.gallery.orderOut(nil);previous.fxPanel.orderOut(nil);previous.focusUntil=0;previous.needsDisplay=true}
  else if !settings.isVisible {settings.center()}
  apply();refresh();if !CommandLine.arguments.contains("--test"){flash()};NSApp.activate(ignoringOtherApps:true);settings.makeKeyAndOrderFront(nil)
 }
 var actions=[NSMenuItem]()
 var tone:NSColor {
  if let rgb=prefs.array(forKey:"RGB") as? [Double],rgb.count==3 {return NSColor(srgbRed:rgb[0],green:rgb[1],blue:rgb[2],alpha:1)}
  return palette[val("Color")]
 }
 @objc func pick(_ well:NSColorWell){guard let c=well.color.usingColorSpace(.sRGB) else{return};prefs.set([c.redComponent,c.greenComponent,c.blueComponent],forKey:"RGB");needsDisplay=true}
 func refresh(){
  let content=settings.contentView!;content.subviews.forEach{$0.removeFromSuperview()};actions=[]
  let scroll=NSScrollView(frame:content.bounds);scroll.hasVerticalScroller=true;scroll.scrollerStyle = .overlay;scroll.drawsBackground=false;content.addSubview(scroll)
  let v=NSView(frame:NSRect(x:0,y:0,width:418,height:690));scroll.documentView=v;v.scroll(NSPoint(x:0,y:690-content.bounds.height))
  controls(v)
  func heading(_ name:String,_ y:Int){
   let label=NSTextField(labelWithString:name);label.font = .boldSystemFont(ofSize:11);label.textColor = .secondaryLabelColor;label.frame=NSRect(x:16,y:y,width:168,height:17);v.addSubview(label)
   let rule=NSBox();rule.boxType = .separator;rule.frame=NSRect(x:180,y:y+9,width:221,height:1);v.addSubview(rule)
  }
  heading("CHARACTERS",661);heading("DANCE & DISPLAY",521);heading("VISUALIZER",381);heading("AUDIO & APP",127)
  var y=490
  for m in optionsMenu.items {
   if let sub=m.submenu {
    if m.title=="Style" {
     let picker=NSPopUpButton(frame:NSRect(x:114,y:341,width:180,height:28));picker.addItems(withTitles:effects);picker.selectItem(at:val("Effect"));picker.target=self;picker.action=#selector(effectPicked(_:));v.addSubview(picker)
     let open=NSButton(title:"Gallery…",target:self,action:#selector(showFX));open.frame=NSRect(x:304,y:341,width:99,height:28);v.addSubview(open)
     let caption=NSTextField(labelWithString:"Style");caption.frame=NSRect(x:16,y:345,width:94,height:20);v.addSubview(caption);y=308;continue
    }
    let label=NSTextField(labelWithString:m.title);label.frame=NSRect(x:16,y:y,width:92,height:20);v.addSubview(label)
    let control=NSSegmentedControl(labels:sub.items.map{$0.title},trackingMode:.selectOne,target:self,action:#selector(change(_:)));control.isEnabled=m.title != "Color" || val("Light")==0;control.tag=actions.count;actions+=sub.items;control.selectedSegment=sub.items.firstIndex{$0.state == .on} ?? 0;control.frame=NSRect(x:114,y:y-3,width:290,height:27);control.segmentDistribution = .fillEqually;control.controlSize = .small;v.addSubview(control);y-=36
   }
  }
  let well=NSColorWell(frame:NSRect(x:116,y:158,width:282,height:26));well.isEnabled=val("Light")==0;well.alphaValue=well.isEnabled ? 1:0.35;well.color=tone;well.target=self;well.action=#selector(pick(_:));v.addSubview(well)
  let label=NSTextField(labelWithString:"Custom color");label.frame=NSRect(x:16,y:159,width:94,height:20);v.addSubview(label)
  for (i,m) in optionsMenu.items.filter({$0.submenu==nil}).enumerated(){
   let b=NSButton(title:m.title,target:self,action:#selector(change(_:)));b.bezelStyle = .rounded;b.tag=actions.count;actions.append(m);b.frame=NSRect(x:14+(i%2)*195,y:94-i/2*30,width:187,height:26);b.controlSize = .small;if m.state == .on {b.title="✓ "+m.title};v.addSubview(b)
  }
 }
 @objc func change(_ sender:NSControl){let index=sender.tag+((sender as? NSSegmentedControl)?.selectedSegment ?? 0);selectItem(actions[index]);refresh()}
 let optionsMenu=NSMenu()
 var tracking:NSTrackingArea?
 let effects=["Off","Silk","Aura","Nova","Orbit","Bloom","Pulse","Spark","Bars","Fireflies","Tunnel","Ribbon"], palette:[NSColor]=[.cyan,.systemPink,.systemOrange,.systemGreen,.systemPurple,.systemYellow,.white]
 func val(_ key:String)->Int { if CommandLine.arguments.contains("--test") && ["Idle","Hidden"].contains(key) {return 0};return prefs.integer(forKey:key) }
 var heldSlot = -1,heldPower=0.0
 var live:Live?, report=0.0
 func listen(){
  ticket+=1;player?.pause();live=nil;let l=Live();live=l;apply();status.button?.title="♫ Live"
  let error=l.start();if error != 0 {status.button?.title="♫ !";status.button?.toolTip="Audio error \(error)";live=nil;apply()}
 }
 func setup(){
  if !prefs.bool(forKey:"DanceV3") && !CommandLine.arguments.contains(where:{$0.hasPrefix("--")}) {
   let old=val("Choreo");prefs.set(old==2 ? 0:(old>2 ? old-1:old),forKey:"Choreo")
   if val("Idle")>2 {prefs.set(1,forKey:"Idle")};prefs.set(true,forKey:"DanceV3")
  }
  if prefs.object(forKey:"PaletteV2")==nil {prefs.set(val("Light")==2 ? 1:0,forKey:"Light");prefs.set(true,forKey:"PaletteV2")}
  updateButton.target=self;updateButton.action=#selector(checkUpdate);checkUpdate()
  if let folder=Bundle.main.resourceURL?.appendingPathComponent("Builtin") {skins=(try? Packs.load(folder)) ?? []}
  if let packs=Bundle.main.resourceURL?.appendingPathComponent("Characters"),let dirs=try? FileManager.default.contentsOfDirectory(at:packs,includingPropertiesForKeys:nil) {
   for dir in dirs.sorted(by:{$0.path<$1.path}) { if let pack=try? Packs.load(dir) {skins+=pack} }
  }
  for path in prefs.stringArray(forKey:"Packs") ?? [] {let url=URL(fileURLWithPath:path);if let pack=try? Packs.load(url){skins+=pack;packURLs.append(url)}}
  mirrored=prefs.bool(forKey:"MirrorMain")
  selected=min(prefs.object(forKey:"Suit")==nil ? 1:val("Suit"),max(0,skins.count-1))
  NotificationCenter.default.addObserver(self,selector:#selector(screensChanged),name:NSApplication.didChangeScreenParametersNotification,object:nil)
  registerForDraggedTypes([.fileURL]); status.button?.title="♫"; status.button?.target=self;status.button?.action=#selector(showSettings)
  prefs.register(defaults:["Suit":1,"Top":1,"Spaces":1,"Effect":1,"Radius":1]); apply()
  let timer=Timer(timeInterval:1/60,repeats:true){ [weak self] _ in self?.tick() };RunLoop.main.add(timer,forMode:.common)
 }
 func tick(){
  if let l=live,l.now-report>2 {report=l.now;UserDefaults.standard.set("active=\(l.active) beats=\(l.count) visible=\(window?.isVisible == true)",forKey:"Signal")}
  let now=ProcessInfo.processInfo.systemUptime
  if primary==nil {for panel in guests {(panel.contentView as? Stage)?.tick()}}
  if fxPanel.isVisible && now-lastFX>0.08 {lastFX=now;animateFX(now)}
  if gallery.isVisible && now-cardTime>0.3 {cardTime=now;for card in cards {card.image=root.skins[card.tag].frames[[0,1,8,9,11,3][Int(now*3)%6]]}}
  if settings.isVisible && now-lastPreview>0.35 {lastPreview=now;preview.image=current?.frames[[0,1,8,9,11,3][Int(now*2)%6]]}
  if now-lastPaint < (music ? (root.guests.count>3 ? 1.0/31:1.0/90):0.12) {return};lastPaint=now
  let active=shown || flashing || draggingFrom != nil
  zz=nap.progress(now,shown && !music && [1,2].contains(val("Idle")))
  window?.ignoresMouseEvents = !active && !hover
  if active || hover { needsDisplay=true } else if window?.isVisible == true {window?.orderOut(nil)}
  if active && window?.isVisible == false {window?.orderFrontRegardless()}
 }
 func apply(){
  let s=CGFloat(3+val("Size")*2)
  window?.setContentSize(NSSize(width:56*s,height:48*s)); window?.level=val("Top")==1 ? .statusBar:.normal
  window?.collectionBehavior=val("Spaces")==1 ? [.canJoinAllSpaces,.fullScreenAuxiliary]:[.fullScreenAuxiliary]
  snap();optionsMenu.removeAllItems()
  func item(_ title:String,_ key:String,_ parent:NSMenu,_ index:Int = -1){
   let m=parent.addItem(withTitle:title,action:#selector(selectItem(_:)),keyEquivalent:""); m.target=self; m.representedObject=key; m.tag=index
   if index>=0 && val(key)==index {m.state = .on}
  }
  item(live == nil ? "Listen to Mac audio":"Stop listening","Live",optionsMenu); item("Open audio…","Open",optionsMenu); item("Play / Pause","Play",optionsMenu); item("Hide dancer","Hidden",optionsMenu,1)
  for (key,title,choices) in [("Idle","On silence",["Hide","Rest","Wait"]),("Choreo","Dance",styles),("Size","Display size",["Small","Medium","Large"]),("Effect","Style",effects),("Light","Color mode",["Fixed","Color Cycle"]),("Color","Color",["Ice","Pink","Amber","Mint","Violet","Sun","Snow"]),("Radius","Effect size",["Small","Medium","Large"])] {
   let sub=NSMenu(); optionsMenu.addItem(withTitle:title,action:nil,keyEquivalent:"").submenu=sub
   for (i,name) in choices.enumerated(){item(name,key,sub,i)}
  }
  item("Always on top","Top",optionsMenu,1); item("All desktops","Spaces",optionsMenu,1); item("Quit","Quit",optionsMenu)
  lastPaint=0;tick()
 }
 @objc func selectItem(_ m:NSMenuItem){
  let k=m.representedObject as! String
  if k=="Color" {prefs.removeObject(forKey:"RGB")}

  if primary != nil && ["Play","Open","Live"].contains(k){root.selectItem(m);apply();return}
  switch k {
  case "Live": if live==nil {listen()} else {live=nil;status.button?.title="♫";apply()}
  case "Quit": NSApp.terminate(nil)
  case "Open": openAudio()
  case "Play": live=nil;status.button?.title="♫";apply(); if let p=player {if p.isPlaying {p.pause()} else {p.play()}} else {openAudio()}
  default: prefs.set(["Top","Spaces","Hidden"].contains(k) ? 1-val(k):m.tag,forKey:k); apply()
  }
 }
 func openAudio(){let panel=NSOpenPanel(); panel.allowedContentTypes=[.audio]; NSApp.activate(ignoringOtherApps:true); if panel.runModal() == .OK {load(panel.url!)} }
 func load(_ url:URL){
  ticket+=1; let id=ticket; status.button?.title="…"
  DispatchQueue.global().async {
   let result=Result {try Grid(url)}
   DispatchQueue.main.async {
    guard id==self.ticket else{return}; self.status.button?.title="♫"
    do {let g=try result.get(); let p=try AVAudioPlayer(contentsOf:url); p.isMeteringEnabled=true; self.live=nil; self.apply();self.player=p; self.grid=g;if self.hasPlayed && self.prefs.bool(forKey:"RotateTracks"){self.advance()};self.hasPlayed=true;p.play()}
    catch {NSAlert(error:error).runModal()}
   }
  }
 }
 override func draggingEntered(_ sender:NSDraggingInfo)->NSDragOperation{.copy}
 override func performDragOperation(_ sender:NSDraggingInfo)->Bool{guard let url=(sender.draggingPasteboard.readObjects(forClasses:[NSURL.self]) as? [URL])?.first else{return false};if url.hasDirectoryPath {install(url)} else {root.load(url)};return true}
 override func updateTrackingAreas(){super.updateTrackingAreas(); if let t=tracking {removeTrackingArea(t)}; tracking=NSTrackingArea(rect:.zero,options:[.inVisibleRect,.activeAlways,.mouseEnteredAndExited],owner:self); addTrackingArea(tracking!)}
 override func mouseEntered(with event:NSEvent){hover=true; needsDisplay=true}
 override func mouseExited(with event:NSEvent){hover=false; needsDisplay=true}
 override func mouseDown(with event:NSEvent){
  let pt=convert(event.locationInWindow,from:nil)
  if pt.y<bounds.height-26 {draggingFrom=pt;return}
  if pt.x>bounds.midX+46 && primary != nil {dismissGuest();return}
  if pt.x<bounds.midX-25 && primary==nil {prefs.set(1-val("Hidden"),forKey:"Hidden"); apply()} else {showSettings()}
 }
 override func draw(_ dirtyRect:NSRect){
  NSColor.clear.setFill(); bounds.fill(using:.copy)
  if previewTime != nil || shown || flashing {
   let beat:Double,level:Double
   var dropPhase=0.0,power=1.0,impact=0.0,lead=false,building=false
   if !music && previewTime==nil {beat=ProcessInfo.processInfo.systemUptime*0.5;level=0;power=0.12}
   else if let l=root.live {beat=l.clock(l.now);level=l.level;power=l.now-l.last>0.24 ? 0:min(1,max(l.drive,l.slow*1.32));dropPhase=max(0,(l.now-l.drop)/l.period);impact=max(0,1-dropPhase/4)}
   else if let p=root.player,let g=root.grid {let t=previewTime ?? p.currentTime;beat=(t-g.offset)/g.period+2;level=g.strength(t);power=max(level,g.strength(max(0,t-0.12)),g.strength(t+0.08));let delta=g.drops.map{t-$0}.min(by:{abs($0)<abs($1)}) ?? 99;dropPhase=max(0,delta/g.period);building=delta < -g.period && delta > -5*g.period;lead=delta < 0 && delta > -g.period;impact=delta>=0 ? max(0,1-delta/(4*g.period)):0} else{return}

   NSGraphicsContext.saveGraphicsState(); let ctx=NSGraphicsContext.current!.cgContext
   ctx.translateBy(x:bounds.midX,y:bounds.width/14); ctx.scaleBy(x:bounds.width/56,y:bounds.width/56); ctx.setShouldAntialias(false)

   ctx.setShouldAntialias(true)
   let effect=val("Effect"),tint=color,pulse=exp(-5*(beat-floor(beat)))
   let idle=previewTime==nil && !music
   if !idle {paintFX(ctx,effect,tint,beat,level,impact,false)}
   do {
    let motion=impact>0 ? dropPhase:max(0,beat)
    let style=val("Choreo"),phase=motion-floor(motion)
    let slot=Int(motion*2)
    if slot != heldSlot || power<0.04 {heldSlot=slot;heldPower=power}
    let k=building && style<2 ? [8,9,11,1,8,9,11,15][Int(motion*2)%8] : keyIndex(style>=2 ? max(0,beat):motion,style,heldPower,impact,lead)
    let now=previewTime ?? ProcessInfo.processInfo.systemUptime
    var pose=k
    if idle {
     switch val("Idle") {
     case 2:pose=hover ? 27:7

     default:pose=hover ? 7:[6,6,0,6,6,7][Int(now/2)%6]
     }
    } else if !lead && !building && impact==0 && heldPower>0.55 && style==0 {
     if now-lastRare>48 && Int(beat)%64==63 && phase<0.18 {lastRare=now;rareStart=beat}
     let dt=beat-rareStart
     if dt>=0 && dt<1 && now-lastRare<1 {pose=[7,19,27][Int(dt*3)]}
    }
    let step=dabStep(beat)
    let art=current?.dab ?? []
    let dab = !idle && style==4 && heldPower>=0.04 && art.count==3 ? art[step.0] : nil
    if mirrored != (dab != nil && step.1) {ctx.scaleBy(x:-1,y:1)}
    guard let pic=dab ?? current?.frames[pose] else {NSGraphicsContext.restoreGraphicsState();return}
    let wave=sin(.pi*motion),strength=min(1,power+impact)
    let rise=k==4 ? 7.0 : ([16,17,25].contains(k) ? 3.0:0.0) + (impact>0 ? 2*impact*sin(.pi*phase):0)
    ctx.translateBy(x:k==10 ? (phase-0.5)*6 : (style<=1 ? 1.6*wave*strength:0),y:rise)

    ctx.interpolationQuality = .high
    let box=NSRect(x:-23,y:-3.77,width:46,height:46)
    if effect==7 && !idle {ctx.setShadow(offset:.zero,blur:4+10*pulse,color:tint.withAlphaComponent(0.55+0.4*impact).cgColor)}
    pic.draw(in:box)
   }; NSGraphicsContext.restoreGraphicsState()
  }
  if let z=zz, !music && shown && previewTime==nil {
   let a=min(1,min(z,1-z)*5)
   let pt=NSPoint(x:bounds.width*0.69,y:bounds.height*(0.62+0.2*z))
   let font=NSFont.boldSystemFont(ofSize:bounds.height*0.09)
   "Zzz".draw(at:pt,withAttributes:[.foregroundColor:NSColor.white.withAlphaComponent(a),.font:font,.strokeColor:NSColor.black.withAlphaComponent(a*0.6),.strokeWidth:-3])
  }
  if flashing {
   let frame=NSBezierPath(roundedRect:bounds.insetBy(dx:3,dy:3),xRadius:14,yRadius:14);frame.lineWidth=3
   NSColor.systemCyan.withAlphaComponent(min(1,(focusUntil-ProcessInfo.processInfo.systemUptime)*2)).setStroke();frame.stroke()
  }
  if hover || flashing {
   let y=bounds.height-26,x=bounds.midX
   NSColor.black.withAlphaComponent(0.86).setFill();NSBezierPath(roundedRect:NSRect(x:x-82,y:y,width:164,height:26),xRadius:12,yRadius:12).fill()
   func text(_ s:String,_ offset:CGFloat,_ color:NSColor){s.draw(at:NSPoint(x:x+offset,y:y+5),withAttributes:[.font:NSFont.systemFont(ofSize:12,weight:.medium),.foregroundColor:color])}
   if primary==nil {text(val("Hidden")==1 ? "Show":"Hide",-71,.white);text("Main",-14,.cyan);text("⚙ Options",18,.white)}
   else {text(role,-72,.cyan);text("⚙ Options",-14,.white);text("✕",56,.systemRed)}
  }
 }
}
class App:NSObject,NSApplicationDelegate {
 let stage=Stage(), panel=NSPanel(contentRect:NSRect(x:80,y:90,width:168,height:144),styleMask:[.borderless,.nonactivatingPanel],backing:.buffered,defer:false)
 func applicationDidFinishLaunching(_ notification:Notification){
  panel.isOpaque=false; panel.backgroundColor = .clear; panel.hasShadow=false; panel.hidesOnDeactivate=false; panel.contentView=stage; stage.setup(); panel.setFrameAutosaveName("DancerPosition"); stage.snap()
  if CommandLine.arguments.contains("--check-ui") {
   var nap=Nap();precondition(nap.progress(0,true)==nil && nap.progress(7,true)==nil);let at=nap.next!;precondition(nap.progress(at+1,true) != nil && nap.progress(at+4,true)==nil && nap.progress(at+5,false)==nil && nap.next==nil)
   precondition(dabStep(0).1 != dabStep(2).1 && dabStep(1.25).0==2 && dabStep(1).0==1);stage.showSettings();guard stage.actions.contains(where:{$0.title=="Color Cycle"}),!stage.actions.contains(where:{$0.title=="Adaptive"}),stage.effects.contains("Bars") else {print("FAIL: adaptive still enabled or no Bars");exit(1)}
   let views=(stage.settings.contentView!.subviews.first as! NSScrollView).documentView!.subviews
   guard !stage.actions.contains(where:{$0.title=="Skeleton"}),views.filter({$0 is NSBox}).count>=2,views.contains(where:{($0 as? NSButton)?.title.contains("Mirror")==true}) else {print("FAIL: missing grouped frame-only panel and mirror");exit(1)}
   guard views.contains(where:{($0 as? NSButton)?.title=="Gallery"}) else {print("FAIL: gallery missing");exit(1)}
   guard !stage.actions.contains(where:{["Sprint","Sleep","Roam"].contains($0.title)}),stage.actions.contains(where:{$0.title=="Dab"}) else {print("FAIL obsolete styles");exit(1)}
   let controls=views.filter{$0 is NSControl}
   for (i,a) in controls.enumerated(){for b in controls.dropFirst(i+1) {if a.frame.intersects(b.frame){print("FAIL overlap",a.frame,b.frame);exit(1)}}}
   stage.showFX();precondition(stage.fxButtons.count==12 && stage.fxButtons.allSatisfy{$0.image?.isValid==true});if let path=ProcessInfo.processInfo.environment["BB_PREVIEWS"] {
    for (name,view) in [("options",stage.settings.contentView!),("fx",stage.fxPanel.contentView!)] {
     view.layoutSubtreeIfNeeded();let bmp=view.bitmapImageRepForCachingDisplay(in:view.bounds)!;view.cacheDisplay(in:view.bounds,to:bmp);try! bmp.representation(using:.png,properties:[:])!.write(to:URL(fileURLWithPath:path).appendingPathComponent(name+".png"))
    }
   };stage.fxPanel.orderOut(nil)
   stage.showGallery();precondition(stage.cards.count==stage.skins.count);if stage.cards.count>1 {let guest=Stage();guest.primary=stage;guest.cardAction(stage.cards[1]);precondition(guest.selected==stage.cards[1].tag);guest.gallery.orderOut(nil)};stage.gallery.orderOut(nil)
   for _ in 0..<8 {stage.spawn()};precondition(stage.guests.count==8)
   for panel in stage.guests {let child=panel.contentView as! Stage;precondition(child.root===stage && child.live==nil && child.player==nil)}
   let extra=stage.guests[0].contentView as! Stage
   stage.refresh();let pane=(stage.settings.contentView!.subviews.first as! NSScrollView).documentView!
   let selector=pane.subviews.first{$0.identifier?.rawValue=="currentDancer"} as! NSPopUpButton
   precondition(selector.numberOfItems==9);selector.selectItem(withTag:1);stage.switchDancer(selector);precondition(extra.settings.isVisible && extra.flashing && !stage.settings.isVisible)
   let screen=NSScreen.main!,limit=screen.dancerArea
   for x in [-50000,50000] {for y in [-50000,50000]{extra.place(NSPoint(x:x,y:y),on:screen);precondition(limit.contains(extra.window!.frame))}}
   extra.place(NSPoint(x:0,y:-50000),on:screen);guard extra.window!.frame.minY==screen.frame.minY else {print("FAIL: reserved dock gap");exit(1)}
   extra.centerDancer();precondition(abs(extra.window!.frame.midX-limit.midX)<=1 && abs(extra.window!.frame.midY-limit.midY)<=1)
   print("12 previews, controls non-overlap, bounds, reset and switching OK")
   let original=stage.mirrored;extra.mirror();precondition(extra.mirrored && stage.mirrored==original && extra.role=="Extra #1");extra.dismissGuest();precondition(stage.guests.count==7)
   stage.dismissGuest();precondition(stage.guests.isEmpty);print("shared audio and independent windows OK");exit(0)
  }
  if CommandLine.arguments.contains("--render") {
   let args=CommandLine.arguments, url=URL(fileURLWithPath:args.last!),folder=URL(fileURLWithPath:args[2]);let g=try! Grid(url)
   stage.grid=g;stage.player=try! AVAudioPlayer(contentsOf:url)
   let start=Double(args[3])!,total=Int(args[4])!
   for i in 0..<total {autoreleasepool {
    let t=start+Double(i)/30;stage.previewTime=t
    let image=NSBitmapImageRep(bitmapDataPlanes:nil,pixelsWide:840,pixelsHigh:720,bitsPerSample:8,samplesPerPixel:4,hasAlpha:true,isPlanar:false,colorSpaceName:.deviceRGB,bytesPerRow:0,bitsPerPixel:0)!
    NSGraphicsContext.saveGraphicsState();NSGraphicsContext.current=NSGraphicsContext(bitmapImageRep:image)
    let ctx=NSGraphicsContext.current!.cgContext;let factor=840/stage.bounds.width;ctx.scaleBy(x:factor,y:factor);stage.draw(stage.bounds)
    NSGraphicsContext.restoreGraphicsState()
    try! image.representation(using:.png,properties:[:])!.write(to:folder.appendingPathComponent("p\(i).png"))
   }};print("rendered",total,g.drops);exit(0)
  }
  if CommandLine.arguments.contains("--test") {
   precondition(!stage.skins.isEmpty && stage.skins.allSatisfy{$0.frames.count==28});stage.showSettings();precondition(stage.settings.isVisible && stage.actions.contains{$0.title=="Freestyle"});stage.settings.orderOut(nil);for style in styles.indices {for n in 0..<480 {let b=Double(n)/24;precondition(keyIndex(b,style,0,0,false)==0 && (style<2 ? keyIndex(b,style,1,0,true)==15 : keyIndex(b,style,1,0,true)==keyIndex(b,style,1,0,false)) && (0..<28).contains(keyIndex(b,style,1,1,false)))}}
   var visited=Set<Int>()
   for i in 0..<192 {visited.insert(keyIndex(Double(i)/2,0,1,0,false))}
   for i in 0..<12 {visited.insert(keyIndex(Double(i)/3,0,1,1,false))}
   visited.insert(keyIndex(2,0,0.15,0,false));precondition(visited==Set(0..<28).subtracting([2,12,13,14]))
   precondition(Set(freestyle).count==combos.count && combos.allSatisfy{$0.count==16});let probe=Live();probe.last=probe.now-1.25;precondition(probe.active);probe.last=probe.now-3;precondition(!probe.active)
   print("Freestyle coverage",visited.count,"pause tests OK")
   let url=URL(fileURLWithPath:CommandLine.arguments.last!); let g=try! Grid(url); print("drops",g.drops);let p=try! AVAudioPlayer(contentsOf:url); p.volume=0; stage.grid=g; stage.player=p; precondition(p.play()); stage.lastPaint=0;stage.tick(); panel.display(); precondition(panel.isVisible && panel.styleMask.contains(.titled)==false); p.pause(); stage.lastPaint=0;stage.tick(); precondition(!panel.isVisible); print("BPM",60/g.period,"offset",g.offset,"play/auto-hide OK"); exit(0)
  }
  if stage.skins.isEmpty {stage.showSettings()}
  if stage.player==nil && stage.ticket==0 {stage.listen()}
 }
 func application(_ sender:NSApplication,open urls:[URL]){if let url=urls.first {stage.load(url)}}
}
let app=NSApplication.shared, delegate=App(); app.delegate=delegate; app.run()
