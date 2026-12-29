#import "ios_camera.h"

#include <atomic>
#include <mutex>

static constexpr int kSize = kip::Camera::kSize;

@implementation KipCameraFeed {
    dispatch_queue_t _queue;            // everything about the session and its pictures happens here
    AVCaptureSession* _session;
    AVCaptureConnection* _connection;
    std::function<void(std::vector<uint32_t>&)> _filter;
    std::mutex _lock;
    std::vector<uint32_t> _picture;
    BOOL _fresh;
    std::atomic<int> _run;              // counts starts and stops; work of an earlier one is dropped
    std::atomic<bool> _waits, _fails;
}

- (instancetype)init {
    if ((self = [super init])) _queue = dispatch_queue_create("kip.camera", DISPATCH_QUEUE_SERIAL);
    return self;
}

- (BOOL)waiting { return _waits; }
- (BOOL)failed { return _fails; }

- (void)startWithOrientation:(AVCaptureVideoOrientation)orientation filter:(std::function<void(std::vector<uint32_t>&)>)filter {
    const int run = ++_run;
    _fails = false;
    _waits = true;
    { std::lock_guard<std::mutex> hold(_lock); _fresh = NO; }
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL granted) {
        dispatch_async(self->_queue, ^{
            if (run != self->_run) return;
            self->_filter = filter;
            if (!granted || ![self openWithOrientation:orientation]) self->_fails = true;
            self->_waits = false;
        });
    }];
}

- (void)stop {
    ++_run;
    _waits = false;
    dispatch_async(_queue, ^{ [self close]; });
}

- (void)close {
    [_session stopRunning];
    _session = nil;
    _connection = nil;
}

- (BOOL)openWithOrientation:(AVCaptureVideoOrientation)orientation {
    [self close];
    AVCaptureDevice* device = [AVCaptureDevice defaultDeviceWithDeviceType:AVCaptureDeviceTypeBuiltInWideAngleCamera mediaType:AVMediaTypeVideo position:AVCaptureDevicePositionFront];
    AVCaptureDeviceInput* input = device ? [AVCaptureDeviceInput deviceInputWithDevice:device error:nil] : nil;
    AVCaptureVideoDataOutput* output = [AVCaptureVideoDataOutput new];
    AVCaptureSession* session = [AVCaptureSession new];
    if (!input || ![session canAddInput:input] || ![session canAddOutput:output]) return NO;
    [session beginConfiguration];
    if ([session canSetSessionPreset:AVCaptureSessionPreset640x480]) session.sessionPreset = AVCaptureSessionPreset640x480;
    [session addInput:input];
    [session addOutput:output];
    output.videoSettings = @{(id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA)};
    output.alwaysDiscardsLateVideoFrames = YES;
    [output setSampleBufferDelegate:self queue:_queue];
    _connection = [output connectionWithMediaType:AVMediaTypeVideo];
    if (_connection.supportsVideoOrientation) _connection.videoOrientation = orientation;
    if (_connection.supportsVideoMirroring) {
        _connection.automaticallyAdjustsVideoMirroring = NO;
        _connection.videoMirrored = NO;         // PhotoBooth makes the mirror
    }
    [session commitConfiguration];
    _session = session;
    [session startRunning];
    return session.running;
}

- (void)turnTo:(AVCaptureVideoOrientation)orientation {
    dispatch_async(_queue, ^{ if (self->_connection.supportsVideoOrientation) self->_connection.videoOrientation = orientation; });
}

- (BOOL)take:(std::vector<uint32_t>&)px {
    std::lock_guard<std::mutex> hold(_lock);
    if (!_fresh) return NO;
    px.swap(_picture);
    _fresh = NO;
    return YES;
}

- (void)captureOutput:(AVCaptureOutput*)output didOutputSampleBuffer:(CMSampleBufferRef)sample fromConnection:(AVCaptureConnection*)connection {
    CVImageBufferRef image = CMSampleBufferGetImageBuffer(sample);
    if (!_session || !image || CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) return;
    const auto* base = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddress(image));
    const size_t row = CVPixelBufferGetBytesPerRow(image);
    const int w = (int)CVPixelBufferGetWidth(image), h = (int)CVPixelBufferGetHeight(image), side = std::min(w, h), left = (w - side) / 2, top = (h - side) / 2;
    std::vector<uint32_t> px((size_t)kSize * kSize);
    for (int y = 0; base && y < kSize; ++y) {
        const auto* from = reinterpret_cast<const uint32_t*>(base + (size_t)(top + y * side / kSize) * row);
        for (int x = 0; x < kSize; ++x) {
            const uint32_t p = from[left + x * side / kSize];       // BGRA
            px[(size_t)y * kSize + x] = 0xFF000000u | (p & 255) << 16 | (p & 0xFF00) | (p >> 16 & 255);
        }
    }
    CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
    if (_filter) _filter(px);
    std::lock_guard<std::mutex> hold(_lock);
    _picture.swap(px);
    _fresh = YES;
}

@end
