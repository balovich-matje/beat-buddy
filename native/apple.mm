#import <AppKit/AppKit.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#import <CoreAudio/CoreAudio.h>
#include <QMap>
#include <QString>
#include <functional>
#include <libproc.h>
#include <vector>
#include <QElapsedTimer>

// WebKit XPC services have launchd as their parent. libSystem exports the
// responsible process lookup without a public declaration. If unavailable,
// keep direct matching and never guess which app owns a shared helper.
extern "C" pid_t responsibility_get_pid_responsible_for_pid(pid_t)
    __attribute__((weak_import));

static QString selectedBundle;
static NSArray<NSNumber *> *selectedClients;
static QElapsedTimer refreshClients;

bool canFilterApps() {
  if (@available(macOS 14.2, *)) return true;
  return false;
}

// Chromium, Electron and some music players render from nested helpers.
// Identify the owner by its actual app directory as well as the CoreAudio ID.
static NSArray<NSNumber *> *audioClients(const QString &bundle) {
  if (bundle.isEmpty()) return @[];
  NSString *identifier = bundle.toNSString();
  NSMutableArray<NSString *> *roots = [NSMutableArray array];
  NSMutableSet<NSNumber *> *owners = [NSMutableSet set];
  for (NSRunningApplication *app in
       [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
    if (app.processIdentifier > 0) [owners addObject:@(app.processIdentifier)];
    NSString *path = app.bundleURL.URLByResolvingSymlinksInPath.path;
    if (path.length) [roots addObject:[path stringByAppendingString:@"/"]];
  }
  AudioObjectPropertyAddress prop = {kAudioHardwarePropertyProcessObjectList,
                                     kAudioObjectPropertyScopeGlobal, 0};
  UInt32 bytes = 0;
  if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject,&prop,0,nullptr,&bytes))
    return nil;
  std::vector<AudioObjectID> ids(bytes/sizeof(AudioObjectID));
  if (bytes && AudioObjectGetPropertyData(kAudioObjectSystemObject,&prop,0,nullptr,&bytes,ids.data()))
    return nil;
  ids.resize(bytes/sizeof(AudioObjectID));
  NSMutableArray<NSNumber *> *matches = [NSMutableArray array];
  for (auto idValue : ids) {
    CFStringRef name = nullptr;
    prop.mSelector = kAudioProcessPropertyBundleID;
    UInt32 size = sizeof(name);
    AudioObjectGetPropertyData(idValue,&prop,0,nullptr,&size,&name);
    NSString *client = (__bridge NSString *)name;
    bool match = [client isEqualToString:identifier];
    bool webKit = [client hasPrefix:@"com.apple.WebKit."];
    if (name) CFRelease(name);
    if (!match && owners.count) {
      pid_t pid = 0;
      size = sizeof(pid);
      prop.mSelector = kAudioProcessPropertyPID;
      char path[PROC_PIDPATHINFO_MAXSIZE] = {};
      if (!AudioObjectGetPropertyData(idValue,&prop,0,nullptr,&size,&pid) && pid > 0) {
        if (webKit && responsibility_get_pid_responsible_for_pid) {
          pid_t owner = responsibility_get_pid_responsible_for_pid(pid);
          match = [owners containsObject:@(owner)];
        } else if (proc_pidpath(pid,path,sizeof(path)) > 0) {
          NSString *file = [NSString stringWithUTF8String:path];
          for (NSString *prefix in roots)
            if ([file hasPrefix:prefix]) { match = true; break; }
        }
      }
    }
    if (match) [matches addObject:@(idValue)];
  }
  return [matches sortedArrayUsingSelector:@selector(compare:)];
}

bool tapClientsChanged() {
  if (selectedBundle.isEmpty() || refreshClients.elapsed()<1250) return false;
  refreshClients.restart();
  NSArray *current = audioClients(selectedBundle);
  return current && ![current isEqualToArray:selectedClients];
}
QMap<QString, QString> runningApps() {
  QMap<QString, QString> apps;
  for (NSRunningApplication *app in NSWorkspace.sharedWorkspace
           .runningApplications) {
    if (app.activationPolicy == NSApplicationActivationPolicyRegular &&
        app.bundleIdentifier.length && app.localizedName.length)
      apps.insert(QString::fromNSString(app.bundleIdentifier),
                  QString::fromNSString(app.localizedName));
  }
  return apps;
}
static AudioObjectID tap, device;
static AudioDeviceIOProcID proc;
void desktops(void *view, bool all) {
  NSWindow *w = [(__bridge NSView *)view window];
  w.hasShadow = NO;
  w.hidesOnDeactivate = NO;
  w.collectionBehavior = NSWindowCollectionBehaviorFullScreenAuxiliary |
                         (all ? NSWindowCollectionBehaviorCanJoinAllSpaces : 0);
}
void stopTap() {
  selectedBundle.clear();
  selectedClients = nil;
  if (proc) {
    AudioDeviceStop(device, proc);
    AudioDeviceDestroyIOProcID(device, proc);
    proc = nullptr;
  }
  if (device) {
    AudioHardwareDestroyAggregateDevice(device);
    device = 0;
  }
  if (tap) {
    AudioHardwareDestroyProcessTap(tap);
    tap = 0;
  }
}
bool beginTap(std::function<void(const float *, int, int, int)> send,
              const QString &bundle, bool exclude) {
  if (@available(macOS 14.2, *)) {
    NSArray *clients = audioClients(bundle);
    if (!clients) return false;
    selectedBundle = bundle;
    selectedClients = clients;
    refreshClients.start();
    // Wait silently for the selected app to start producing audio.
    if (!bundle.isEmpty() && !exclude && !clients.count) return true;
    CATapDescription *desc = bundle.isEmpty() || exclude
        ? [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:clients]
        : [[CATapDescription alloc] initStereoMixdownOfProcesses:clients];
    // Refresh explicit process IDs via tapClientsChanged(). Restoring by
    // bundle ID could subscribe to a different app's WebKit process.
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (@available(macOS 26.0, *))
      desc.processRestoreEnabled = NO;
#endif
    desc.name = @"BeatBuddy";
    [desc setPrivate:YES];
    if (AudioHardwareCreateProcessTap(desc, &tap))
      return false;
    NSDictionary *cfg = @{
      @kAudioAggregateDeviceNameKey : @"BeatBuddy",
      @kAudioAggregateDeviceUIDKey : NSUUID.UUID.UUIDString,
      @kAudioAggregateDeviceIsPrivateKey : @YES,
      @kAudioAggregateDeviceTapAutoStartKey : @YES,
      @kAudioAggregateDeviceTapListKey : @[
        @{@kAudioSubTapUIDKey : desc.UUID.UUIDString}
      ]
    };
    if (AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)cfg,
                                           &device)) {
      stopTap();
      return false;
    }
    AudioStreamBasicDescription fmt = {};
    UInt32 sz = sizeof(fmt);
    AudioObjectPropertyAddress addr = {kAudioTapPropertyFormat,
                                       kAudioObjectPropertyScopeGlobal, 0};
    if (AudioObjectGetPropertyData(tap, &addr, 0, nullptr, &sz, &fmt)) {
      stopTap();
      return false;
    }
    int rate = fmt.mSampleRate;
    if (AudioDeviceCreateIOProcIDWithBlock(
            &proc, device,
            dispatch_queue_create("BeatBuddy", DISPATCH_QUEUE_SERIAL),
            ^(const AudioTimeStamp *, const AudioBufferList *in,
              const AudioTimeStamp *, AudioBufferList *,
              const AudioTimeStamp *) {
              if (in && in->mNumberBuffers) {
                auto b = in->mBuffers[0];
                if (b.mData && b.mNumberChannels)
                  send((float *)b.mData, b.mDataByteSize / 4, b.mNumberChannels,
                       rate);
              }
            }) ||
        AudioDeviceStart(device, proc)) {
      stopTap();
      return false;
    }
    return true;
  }
  return false;
}
bool powerSaving() {
  if (@available(macOS 12.0, *)) return NSProcessInfo.processInfo.lowPowerModeEnabled;
  return false;
}
