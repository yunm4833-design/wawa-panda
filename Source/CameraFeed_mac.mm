#include "CameraFeed.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>

#include <cstring>
#include <utility>

@interface WawaPandaCameraFrameDelegateV04 : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
{
    CameraFeed::Receiver receiver;
}
- (instancetype)initWithReceiver:(CameraFeed::Receiver)callback;
@end

@implementation WawaPandaCameraFrameDelegateV04

- (instancetype)initWithReceiver:(CameraFeed::Receiver)callback
{
    if ((self = [super init]))
        receiver = std::move(callback);
    return self;
}

- (void)captureOutput:(AVCaptureOutput*)output
        didOutputSampleBuffer:(CMSampleBufferRef)sample
        fromConnection:(AVCaptureConnection*)connection
{
    juce::ignoreUnused(output, connection);
    auto* buffer = CMSampleBufferGetImageBuffer(sample);
    if (buffer == nullptr || CVPixelBufferGetPixelFormatType(buffer) != kCVPixelFormatType_32BGRA
        || CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
    {
        return;
    }

    const auto width = CVPixelBufferGetWidth(buffer);
    const auto height = CVPixelBufferGetHeight(buffer);
    const auto stride = CVPixelBufferGetBytesPerRow(buffer);
    const auto* bytes = static_cast<const unsigned char*>(CVPixelBufferGetBaseAddress(buffer));
    juce::Image frame;
    if (bytes != nullptr && width > 0 && height > 0 && width <= 4096 && height <= 4096 && stride >= 4 * width)
    {
        frame = juce::Image(juce::Image::ARGB, static_cast<int>(width), static_cast<int>(height), false);
        juce::Image::BitmapData destination(frame, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < destination.height; ++y)
            std::memcpy(destination.getLinePointer(y), bytes + static_cast<std::size_t>(y) * stride, 4 * width);
    }
    CVPixelBufferUnlockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly);
    if (frame.isValid())
        receiver(std::move(frame));
}
@end

namespace
{
class AppleCameraFeed final : public CameraFeed
{
public:
    AppleCameraFeed() = default;

    ~AppleCameraFeed() override
    {
        auto* capture = session;
        auto* frames = output;
        dispatch_sync(sessionQueue, ^{
            [frames setSampleBufferDelegate:nil queue:nullptr];
            [capture stopRunning];
        });
        dispatch_sync(frameQueue, ^{});
    }

    bool configure(Receiver receiver)
    {
        auto* discovery = [AVCaptureDeviceDiscoverySession
            discoverySessionWithDeviceTypes:@[AVCaptureDeviceTypeBuiltInWideAngleCamera]
            mediaType:AVMediaTypeVideo position:AVCaptureDevicePositionUnspecified];
        auto* device = discovery.devices.firstObject;
        if (device == nil)
            device = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
        if (device == nil)
            return false;

        auto* input = [AVCaptureDeviceInput deviceInputWithDevice:device error:nullptr];
        if (input == nil || ![session canAddInput:input] || ![session canAddOutput:output])
            return false;

        delegate = [[WawaPandaCameraFrameDelegateV04 alloc] initWithReceiver:std::move(receiver)];
        [session beginConfiguration];
        if ([session canSetSessionPreset:AVCaptureSessionPreset640x480])
            session.sessionPreset = AVCaptureSessionPreset640x480;
        [session addInput:input];
        output.alwaysDiscardsLateVideoFrames = YES;
        output.videoSettings = @{ (__bridge NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA) };
        [output setSampleBufferDelegate:delegate queue:frameQueue];
        [session addOutput:output];
        [session commitConfiguration];

        auto* capture = session;
        dispatch_async(sessionQueue, ^{ [capture startRunning]; });
        return true;
    }

private:
    AVCaptureSession* session = [[AVCaptureSession alloc] init];
    AVCaptureVideoDataOutput* output = [[AVCaptureVideoDataOutput alloc] init];
    WawaPandaCameraFrameDelegateV04* delegate = nil;
    dispatch_queue_t frameQueue = dispatch_queue_create("com.wawapanda.audio.camera-frames", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_t sessionQueue = dispatch_queue_create("com.wawapanda.audio.camera-session", DISPATCH_QUEUE_SERIAL);
};
}

std::unique_ptr<CameraFeed> CameraFeed::open(Receiver receiver)
{
    @autoreleasepool
    {
        auto feed = std::make_unique<AppleCameraFeed>();
        if (feed->configure(std::move(receiver)))
            return feed;
    }
    return {};
}
