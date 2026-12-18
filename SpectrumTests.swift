import Foundation
@main struct SpectrumTests {
 static func main(){
  func result(_ freq:Double,_ volume:Double)->[Double]{let s=Spectrum(rate:48000);for i in 0..<9600 {s.feed(volume*sin(2*Double.pi*freq*Double(i)/48000))};return s.bands}
  let a=result(120,0.05),b=result(120,0.95),c=result(5200,0.9)
  precondition(a.count==21 && a.max()!>0.5 && a.firstIndex(of:a.max()!)! < c.firstIndex(of:c.max()!)!)
  precondition(zip(a,b).allSatisfy{abs($0-$1)<0.025});precondition(result(200,0).max()==0);print("21 bands: gain invariance, bass/treble separation and silence OK")
 }
}