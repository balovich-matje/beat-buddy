import AppKit
import Foundation

public final class Updates {
    private let repository: String?
    private let currentVersion: String?
    private var verifiedReleaseURL: URL?

    public convenience init() {
        self.init(repository: Bundle.main.object(forInfoDictionaryKey: "BeatBuddyRepo") as? String,
                  currentVersion: Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String)
    }

    init(repository: String?, currentVersion: String?) {
        self.repository = Self.validRepository(repository)
        self.currentVersion = currentVersion
    }

    public func check(_ button: NSButton) {
        guard let repository, let currentVersion else {
            button.title = "Updates not configured"; button.isEnabled = false
            return
        }
        var request = URLRequest(url: URL(string: "https://api.github.com/repos/\(repository)/releases/latest")!)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        button.title="Checking…";button.isEnabled=false
        URLSession.shared.dataTask(with: request) { [weak self, weak button] data, response, _ in
            guard let self, let button,
                  let response = response as? HTTPURLResponse, response.statusCode == 200,
                  let data,
                  let release = try? JSONDecoder().decode(Release.self, from: data),
                  let url = URL(string: release.html_url),
                  Self.isVerifiedReleaseURL(url.absoluteString, repository: repository) else {
                DispatchQueue.main.async {button?.title="Retry update check";button?.isEnabled=true};return
            }
            DispatchQueue.main.async {
                guard Self.isNewer(release.tag_name, than: currentVersion) else {button.title="Up to date";button.isEnabled=true;return}
                self.verifiedReleaseURL = url
                button.title = "Update Available — \(release.tag_name)"
                button.isEnabled = true
                button.target = self
                button.action = #selector(self.openRelease(_:))
            }
        }.resume()
    }

    @objc private func openRelease(_ sender: NSButton) {
        guard let url = verifiedReleaseURL,
              Self.isVerifiedReleaseURL(url.absoluteString, repository: repository ?? "") else { return }
        NSWorkspace.shared.open(url)
    }

    static func isNewer(_ candidate: String, than current: String) -> Bool {
        func parts(_ version: String) -> [Int]? {
            let normalized = version.hasPrefix("v") ? String(version.dropFirst()) : version
            let components = normalized.split(separator: ".", omittingEmptySubsequences: false)
            guard !components.isEmpty, components.allSatisfy({ !$0.isEmpty && $0.allSatisfy(\.isNumber) }) else { return nil }
            let result=components.compactMap { Int($0) };return result.count == components.count ? result:nil
        }
        guard var lhs = parts(candidate), var rhs = parts(current) else { return false }
        let count = max(lhs.count, rhs.count)
        lhs += Array(repeating: 0, count: count - lhs.count)
        rhs += Array(repeating: 0, count: count - rhs.count)
        return lhs.lexicographicallyPrecedes(rhs) == false && lhs != rhs
    }

    static func isVerifiedReleaseURL(_ value: String, repository: String) -> Bool {
        guard let url = URL(string: value), url.scheme?.lowercased() == "https",
              url.host?.lowercased() == "github.com", url.port == nil, url.user == nil, url.password == nil,
              let repo = validRepository(repository) else { return false }
        let expected = "/\(repo)/releases/tag/"
        return url.path.hasPrefix(expected) && url.path.count > expected.count && url.query == nil && url.fragment == nil
    }

    private static func validRepository(_ value: String?) -> String? {
        guard let value else { return nil }
        let pieces = value.split(separator: "/", omittingEmptySubsequences: false)
        guard pieces.count == 2, pieces.allSatisfy({ !$0.isEmpty && $0.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "-" || $0 == "_" || $0 == ".") } }) else { return nil }
        return value
    }

    private struct Release: Decodable {
        let tag_name: String
        let html_url: String
    }
}
