import Foundation
// Parallel constant-Q resonators. Smooth power before scaling relative to a slow reference.
final class Spectrum {
 struct Filter {
  let cosine,sine,mix,weight: Double
  var x=0.0,y=0.0,power=0.0
 }
 private var filters:[Filter]
 private let hop:Int
 private var samples=0,reference=0.0
 private(set) var bands=Array(repeating:0.0,count:21)
 init(rate:Double){
  hop=max(1,Int(rate/40));filters=(0..<21).map { i in
   let f=50*pow(min(15000,rate*0.42)/50,Double(i)/20)
   let a=2*Double.pi*f/rate,damp=exp(-a*0.1)
   return Filter(cosine:cos(a)*damp,sine:sin(a)*damp,mix:1-damp,weight:pow(f/100,0.36))
  }
 }
 @inline(__always) func feed(_ input:Double){
  for i in filters.indices {
   var f=filters[i];let x=f.x*f.cosine-f.y*f.sine+input*f.mix
   f.y=f.y*f.cosine+f.x*f.sine;f.x=x;f.power+=x*x+f.y*f.y;filters[i]=f
  }
  samples+=1
  if samples<hop {return};samples=0
  var peak=0.0
  for i in filters.indices {let magnitude=sqrt(filters[i].power/Double(hop))*filters[i].weight;filters[i].power=0;peak=max(peak,magnitude);bands[i]=magnitude}
  reference=max(peak,reference*0.965,0.00001)
  for i in bands.indices {bands[i]=max(0,1+log10(max(1e-8,bands[i]/reference))/1.65)}
 }
}
