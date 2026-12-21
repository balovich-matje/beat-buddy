#import <AppKit/AppKit.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#import <CoreAudio/CoreAudio.h>
#include <QMap>
#include <QString>
#include <functional>
bool canFilterApps() {
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
  if (@available(macOS 26.0, *))
    return true;
#endif
  return false;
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
    CATapDescription *desc =
        bundle.isEmpty() || exclude
            ? [[CATapDescription alloc]
                  initStereoGlobalTapButExcludeProcesses:@[]]
            : [[CATapDescription alloc] initStereoMixdownOfProcesses:@[]];
    if (!bundle.isEmpty()) {
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
      if (@available(macOS 26.0, *)) {
        desc.bundleIDs = @[ bundle.toNSString() ];
        desc.processRestoreEnabled = YES;
      } else
#endif
        return false;
    }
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