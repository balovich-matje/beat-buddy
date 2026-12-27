// Offline helper. Input is a directory of numbered, upright PNGs.
import Foundation
import Vision

let request = VNDetectHumanBodyPoseRequest()
let joints: [(String, VNHumanBodyPoseObservation.JointName)] = [
    ("nose", .nose), ("neck", .neck), ("root", .root),
    ("ls", .leftShoulder), ("rs", .rightShoulder),
    ("le", .leftElbow), ("re", .rightElbow),
    ("lw", .leftWrist), ("rw", .rightWrist),
    ("lh", .leftHip), ("rh", .rightHip),
    ("lk", .leftKnee), ("rk", .rightKnee),
    ("la", .leftAnkle), ("ra", .rightAnkle)
]
let dir = URL(fileURLWithPath: CommandLine.arguments[1])
let files = try FileManager.default.contentsOfDirectory(atPath: dir.path)
for file in files.filter({ $0.hasSuffix(".png") }).sorted() {
    try autoreleasepool {
        let handler = VNImageRequestHandler(url: dir.appendingPathComponent(file), options: [:])
        try handler.perform([request])
        let people = try (request.results ?? []).map { observation in
            var points = [String: [Double]]()
            let detected = try observation.recognizedPoints(.all)
            for (key, name) in joints {
                if let p = detected[name], p.confidence > 0 {
                    points[key] = [p.location.x, 1 - p.location.y, Double(p.confidence)]
                }
            }
            return points
        }
        let data = try JSONSerialization.data(withJSONObject: people, options: [.sortedKeys])
        print(String(decoding: data, as: UTF8.self))
    }
}
