import AppKit
import Foundation

struct Skin {
    let name: String
    let frames: [NSImage]
    let dab: [NSImage]
}

enum Packs {
    private struct Manifest: Decodable {
        let version: Int
        let poses: [Pose]
        let skins: [SkinRecord]
    }
    private struct Pose: Decodable {
        let id: String
        let fallback: String?
    }
    private struct SkinRecord: Decodable {
        let id: String
        let name: String
        let frames: [String: String]
    }

    static func load(_ folder: URL) throws -> [Skin] {
        let root = folder.standardizedFileURL.resolvingSymlinksInPath()
        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(atPath: root.path, isDirectory: &isDirectory), isDirectory.boolValue else {
            throw PackError.invalidFolder
        }
        let manifestURL = root.appendingPathComponent("pack.json")
        guard isInside(manifestURL, root: root), FileManager.default.fileExists(atPath: manifestURL.path) else {
            throw PackError.invalidManifest("missing pack.json")
        }
        let data: Data
        do { data = try Data(contentsOf: manifestURL) }
        catch { throw PackError.invalidManifest("cannot read pack.json: \(error.localizedDescription)") }
        let manifest: Manifest
        do { manifest = try JSONDecoder().decode(Manifest.self, from: data) }
        catch { throw PackError.invalidManifest("schema: \(error.localizedDescription)") }
        guard manifest.version == 1 else { throw PackError.invalidManifest("version must be 1") }
        guard manifest.poses.count == 28 else { throw PackError.invalidManifest("exactly 28 poses are required") }
        var poseByID: [String: Pose] = [:]
        for pose in manifest.poses {
            guard validID(pose.id), poseByID[pose.id] == nil else { throw PackError.invalidManifest("invalid or duplicate pose id: \(pose.id)") }
            poseByID[pose.id] = pose
        }
        for pose in manifest.poses {
            if let fallback = pose.fallback, !validID(fallback) || poseByID[fallback] == nil {
                throw PackError.invalidManifest("unknown fallback pose: \(fallback)")
            }
        }
        guard !manifest.skins.isEmpty else { throw PackError.invalidManifest("at least one skin is required") }
        var skinIDs = Set<String>()
        for skin in manifest.skins {
            guard validID(skin.id), skinIDs.insert(skin.id).inserted, !skin.name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else {
                throw PackError.invalidManifest("invalid or duplicate skin id/name")
            }
            for (poseID, _) in skin.frames where poseByID[poseID] == nil {
                throw PackError.invalidManifest("unknown pose in skin \(skin.id): \(poseID)")
            }
        }
        return try manifest.skins.map { skin in
            var resolved = [String: URL]()
            for pose in manifest.poses {
                if let path = skin.frames[pose.id] {
                    resolved[pose.id] = try assetURL(path, root: root)
                }
            }
            var loading = Set<String>()
            func imageURL(_ poseID: String) throws -> URL {
                guard let pose = poseByID[poseID] else { throw PackError.invalidManifest("unknown pose: \(poseID)") }
                if let url = resolved[poseID] { return url }
                guard loading.insert(poseID).inserted else { throw PackError.invalidManifest("fallback cycle at pose \(poseID)") }
                defer { loading.remove(poseID) }
                guard let fallback = pose.fallback else { throw PackError.invalidManifest("skin \(skin.id) missing pose \(poseID) without fallback") }
                return try imageURL(fallback)
            }
            let frames = try manifest.poses.map { pose -> NSImage in
                let url = try imageURL(pose.id)
                guard let image = NSImage(contentsOf: url), image.isValid, image.size.width > 0, image.size.height > 0 else {
                    throw PackError.invalidImage(url.path)
                }
                return image
            }
            var dab = [NSImage]()
            if let stand = skin.frames["stand"], stand.hasSuffix("0.png") {
                for suffix in ["Dab", "Ease", "Center"] {
                    let path = String(stand.dropLast(5)) + suffix + ".png"
                    guard let url = try? assetURL(path, root: root), let image = NSImage(contentsOf: url), image.isValid else { break }
                    dab.append(image)
                }
            }
            return Skin(name: skin.name, frames: frames, dab: dab.count == 3 ? dab : [])
        }
    }

    private static func validID(_ value: String) -> Bool {
        !value.isEmpty && value.range(of: "^[A-Za-z0-9][A-Za-z0-9._-]*$", options: .regularExpression) != nil
    }

    private static func isInside(_ url: URL, root: URL) -> Bool {
        let path = url.standardizedFileURL.resolvingSymlinksInPath().path
        return path.hasPrefix(root.path + "/")
    }

    private static func assetURL(_ path: String, root: URL) throws -> URL {
        guard !path.isEmpty, !path.hasPrefix("/"), !path.contains("\\"), !path.split(separator: "/", omittingEmptySubsequences: false).contains("..") else {
            throw PackError.invalidManifest("asset path must be relative and contained: \(path)")
        }
        let url = root.appendingPathComponent(path).standardizedFileURL
        guard isInside(url, root: root), FileManager.default.fileExists(atPath: url.path) else {
            throw PackError.invalidManifest("missing or escaping asset: \(path)")
        }
        return url
    }
}

enum PackError: Error, LocalizedError {
    case invalidFolder, invalidManifest(String), invalidImage(String)
    var errorDescription: String? {
        switch self {
        case .invalidFolder: return "Pack folder does not exist or is not a directory"
        case .invalidManifest(let message): return "Invalid pack manifest: \(message)"
        case .invalidImage(let path): return "Invalid image: \(path)"
        }
    }
}