import AppKit
@main struct UpdateChecks {
 static func main(){
  let repo="example/BeatBuddy",url="https://github.com/example/BeatBuddy/releases/tag/v0.3.0"
  precondition(Updates.isNewer("v0.3.0",than:"0.2.9"))
  precondition(!Updates.isNewer("v1.0",than:"1.0.0"))
  precondition(!Updates.isNewer("v2-beta",than:"1.0"))
  precondition(Updates.isVerifiedReleaseURL(url,repository:repo))
  precondition(!Updates.isVerifiedReleaseURL(url,repository:"someone/else"))
  guard !Updates.isVerifiedReleaseURL(url.replacingOccurrences(of:"github.com",with:"github.com:8000"),repository:repo) else {print("FAIL: unexpected port");exit(1)}
  let _=NSApplication.shared;let b=NSButton();Updates(repository:nil,currentVersion:"1").check(b);precondition(!b.isEnabled)
  print("Update checks passed")
 }
}
