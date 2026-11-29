#include "CameraPermission.h"

#include <juce_events/juce_events.h>

#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>
#include <Security/SecTask.h>

namespace
{
bool hasEntitlement(SecTaskRef task, CFStringRef entitlement)
{
    if (task == nullptr)
        return false;
    auto* value = SecTaskCopyValueForEntitlement(task, entitlement, nullptr);
    const auto enabled = value != nullptr && CFEqual(value, kCFBooleanTrue);
    if (value != nullptr)
        CFRelease(value);
    return enabled;
}
}

void requestWawaCameraAccess(std::function<void(CameraAccess)> completion)
{
    @autoreleasepool
    {
        const NSOperatingSystemVersion minimumRuntime { 13, 4, 0 };
        if (![[NSProcessInfo processInfo] isOperatingSystemAtLeastVersion:minimumRuntime])
        {
            completion(CameraAccess::unsupported);
            return;
        }

        // TCC may terminate the host when the usage description is missing.
        // Read the hosting process's Info.plist, never the plug-in bundle's.
        id purpose = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"NSCameraUsageDescription"];
        if (![purpose isKindOfClass:[NSString class]] || [(NSString*) purpose length] == 0)
        {
            completion(CameraAccess::missingHostPermission);
            return;
        }

        auto* task = SecTaskCreateFromSelf(kCFAllocatorDefault);
        const auto blocked = hasEntitlement(task, CFSTR("com.apple.security.app-sandbox"))
            && !hasEntitlement(task, CFSTR("com.apple.security.device.camera"));
        if (task != nullptr)
            CFRelease(task);
        if (blocked)
        {
            completion(CameraAccess::missingHostPermission);
            return;
        }

        const auto authorization = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
        if (authorization == AVAuthorizationStatusAuthorized)
            completion(CameraAccess::granted);
        else if (authorization == AVAuthorizationStatusNotDetermined)
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL granted) {
                const auto access = granted ? CameraAccess::granted : CameraAccess::denied;
                juce::MessageManager::callAsync([completion, access] { completion(access); });
            }];
        else
            completion(CameraAccess::denied);
    }
}
