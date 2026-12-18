import AppKit
import Foundation

func expectFailure(_ label: String, _ operation: () throws -> Void) throws {
    do { try operation(); fatalError("Expected failure: \(label)") }
    catch is PackError { print("PASS rejection: \(label)") }
}
func png(_ url: URL) throws {
    let image = NSImage(size: NSSize(width: 2, height: 2))
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 2, pixelsHigh: 2, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    image.addRepresentation(rep)
    try image.tiffRepresentation!.write(to: url)
    let bitmap = NSBitmapImageRep(data: image.tiffRepresentation!)!
    try bitmap.representation(using: .png, properties: [:])!.write(to: url)
}
func fixture(_ modify: (inout [String: Any]) -> Void = {_ in}) throws -> URL {
    let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
    try FileManager.default.createDirectory(at: root.appendingPathComponent("frames"), withIntermediateDirectories: true)
    try png(root.appendingPathComponent("frames/a.png"))
    var manifest: [String: Any] = [
        "version": 1,
        "poses": (0..<28).map { ["id": "p\($0)"] },
        "skins": [["id": "default", "name": "Default", "frames": Dictionary(uniqueKeysWithValues: (0..<28).map { ("p\($0)", "frames/a.png") })]]
    ]
    modify(&manifest)
    try JSONSerialization.data(withJSONObject: manifest).write(to: root.appendingPathComponent("pack.json"))
    return root
}
func cleanup(_ url: URL) { try? FileManager.default.removeItem(at: url) }

@main
struct PackTests {
static func main() throws {
let valid = try fixture()
defer { cleanup(valid) }
let skins = try Packs.load(valid)
assert(skins.count == 1 && skins[0].name == "Default" && skins[0].frames.count == 28)
assert(skins[0].frames.allSatisfy { $0.isValid && $0.size.width == 2 && $0.size.height == 2 })
print("PASS valid pack loads 28 equal-size images")

let fallback = try fixture { value in
    var skins = value["skins"] as! [[String: Any]]
    var frames = skins[0]["frames"] as! [String: String]
    frames.removeValue(forKey: "p27")
    skins[0]["frames"] = frames
    value["skins"] = skins
    var poses = value["poses"] as! [[String: Any]]
    poses[27]["fallback"] = "p0"
    value["poses"] = poses
}
defer { cleanup(fallback) }
let fallbackSkins = try Packs.load(fallback)
assert(fallbackSkins[0].frames.count == 28)
print("PASS optional fallback fills omitted frame")

let badCount = try fixture { $0["poses"] = Array(($0["poses"] as! [[String: Any]]).prefix(27)) }
defer { cleanup(badCount) }
try expectFailure("pose count") { _ = try Packs.load(badCount) }

let traversal = try fixture { value in
    var skins = value["skins"] as! [[String: Any]]
    skins[0]["frames"] = Dictionary(uniqueKeysWithValues: (0..<28).map { ("p\($0)", "../outside.png") })
    value["skins"] = skins
}
defer { cleanup(traversal) }
try expectFailure("path traversal") { _ = try Packs.load(traversal) }

let missing = try fixture { value in
    var skins = value["skins"] as! [[String: Any]]
    var frames = skins[0]["frames"] as! [String: String]
    frames.removeValue(forKey: "p27")
    skins[0]["frames"] = frames
    value["skins"] = skins
}
defer { cleanup(missing) }
try expectFailure("missing required frame") { _ = try Packs.load(missing) }

let badImage = try fixture()
try Data("not an image".utf8).write(to: badImage.appendingPathComponent("frames/a.png"))
defer { cleanup(badImage) }
try expectFailure("invalid image") { _ = try Packs.load(badImage) }
if let path = ProcessInfo.processInfo.environment["CHECK_ATLAS"] {
 let cast = try Packs.load(URL(fileURLWithPath:path))
 precondition(!cast.isEmpty && cast.allSatisfy { $0.dab.count == 3 })
 print("PASS dynamic Dab / Ease / Center",cast.map{$0.name})
}
}
}