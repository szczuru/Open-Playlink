// The front camera of iOS devices for the photo of the player.
#pragma once
#include "../common/camera.hpp"

#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

@interface KipCameraFeed : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
- (void)startWithOrientation:(AVCaptureVideoOrientation)orientation filter:(std::function<void(std::vector<uint32_t>&)>)filter;
- (void)stop;
- (void)turnTo:(AVCaptureVideoOrientation)orientation;
- (BOOL)take:(std::vector<uint32_t>&)px;
@property(readonly) BOOL waiting, failed;
@end

class IosCamera : public kip::Camera {
public:
    void start() override { orientation_ = current(); [feed_ startWithOrientation:orientation_ filter:filter]; }
    void stop() override { [feed_ stop]; }
    bool waiting() override { return feed_.waiting; }
    bool failed() override { return feed_.failed; }
    bool frame(std::vector<uint32_t>& px) override {
        if (const AVCaptureVideoOrientation now = current(); now != orientation_) [feed_ turnTo:orientation_ = now];
        return [feed_ take:px];
    }
    __weak UIView* view = nil;          // tells which way up the screen is
private:
    AVCaptureVideoOrientation current() const {
        switch (view.window.windowScene.interfaceOrientation) {
        case UIInterfaceOrientationLandscapeLeft: return AVCaptureVideoOrientationLandscapeLeft;
        case UIInterfaceOrientationPortrait: return AVCaptureVideoOrientationPortrait;
        case UIInterfaceOrientationPortraitUpsideDown: return AVCaptureVideoOrientationPortraitUpsideDown;
        default: return AVCaptureVideoOrientationLandscapeRight;
        }
    }
    KipCameraFeed* feed_ = [KipCameraFeed new];
    AVCaptureVideoOrientation orientation_ = AVCaptureVideoOrientationLandscapeRight;
};
