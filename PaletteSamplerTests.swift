import AppKit

@main
struct PaletteSamplerStandaloneTests {
    static func main() {
        let sampler = PaletteSampler()
        precondition(sampler.rainbow(time: 0, speed: 0).isEqual(sampler.rainbow(time: 120, speed: 0)))
        precondition(sampler.rainbow(time: 0, speed: 1).isEqual(sampler.rainbow(time: 10, speed: 1)))
        precondition(sampler.rainbow(time: 17, speed: -1).isEqual(sampler.rainbow(time: 17, speed: 0)))
        let high = sampler.rainbow(time: 17, speed: 2)
        precondition(high.isEqual(sampler.rainbow(time: 17, speed: 1)))
        precondition(abs(high.alphaComponent - 1) < 0.001)
        print("PaletteSampler standalone tests passed")
    }
}