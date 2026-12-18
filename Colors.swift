import AppKit
final class PaletteSampler {
    public func rainbow(time: Double, speed: Double) -> NSColor {
        let boundedSpeed = min(1, max(0, speed.isFinite ? speed : 0))
        let period = 120 - boundedSpeed * 110
        let phase = time.isFinite ? time / period : 0
        let hue = CGFloat(phase - floor(phase))
        return NSColor(hue: hue, saturation: 0.9, brightness: 1, alpha: 1)
    }

}
