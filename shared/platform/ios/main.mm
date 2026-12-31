// iOS front end of the ports: Metal puts the screens together (ios_gpu.h of Knowledge is Power), with touch, the system keyboard, BSD
// sockets and RemoteIO.
#include "../../../apps/knowledge-is-power/port/platform/common/bsd_udp.hpp"
#include "../common/mixer.hpp"

#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMotion/CoreMotion.h>
#import <UIKit/UIKit.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <map>

#import "../../../apps/knowledge-is-power/port/platform/ios/ios_camera.h"
#import "../../../apps/knowledge-is-power/port/platform/ios/ios_gpu.h"

using namespace playlink;

// --- system services --------------------------------------------------------

static double seconds() { return CACurrentMediaTime(); }

// Like "pl", "en-us" or "zh-hant".
static std::string systemLanguage() {
    NSString* name = NSLocale.preferredLanguages.firstObject ?: @"en";
    NSLocale* locale = [NSLocale localeWithLocaleIdentifier:name];
    const std::string language = locale.languageCode.UTF8String ?: "en", country = locale.countryCode.UTF8String ?: "";
    std::string script = locale.scriptCode.UTF8String ?: "";
    if (language == "zh") return script == "Hant" || country == "TW" || country == "HK" ? "zh-hant" : "zh-hans";
    if (language == "es" && !country.empty() && country != "ES") return "es-419";
    std::string all = language;
    if (!country.empty() && (language == "en" || language == "pt")) all += "-" + country;
    for (char& c : all) c = (char)tolower((unsigned char)c);
    return all;
}

static std::string modelName() {
    utsname u;
    uname(&u);
    return u.machine;       // e.g. iPhone12,1
}

// Address and mask of the Wi-Fi network, in host order.
static bool wifi(uint32_t& ip, uint32_t& mask) {
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return false;
    bool found = false;
    for (ifaddrs* i = list; i && !found; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || strcmp(i->ifa_name, "en0")) continue;
        ip = ntohl(reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr.s_addr);
        mask = ntohl(reinterpret_cast<sockaddr_in*>(i->ifa_netmask)->sin_addr.s_addr);
        found = true;
    }
    freeifaddrs(list);
    return found;
}

// --- sound ------------------------------------------------------------------

class AudioOutput {
public:
    explicit AudioOutput(Mixer& mixer) : mixer_(mixer) {
        AudioComponentDescription want{};
        want.componentType = kAudioUnitType_Output;
        want.componentSubType = kAudioUnitSubType_RemoteIO;
        want.componentManufacturer = kAudioUnitManufacturer_Apple;
        AudioComponent c = AudioComponentFindNext(nullptr, &want);
        if (!c || AudioComponentInstanceNew(c, &unit_) != noErr) { unit_ = nullptr; return; }
        AudioStreamBasicDescription f{};
        f.mSampleRate = 48000;
        f.mFormatID = kAudioFormatLinearPCM;
        f.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
        f.mChannelsPerFrame = 2;
        f.mBitsPerChannel = 16;
        f.mFramesPerPacket = 1;
        f.mBytesPerFrame = f.mBytesPerPacket = 4;
        AURenderCallbackStruct callback{render, this};
        AudioUnitSetProperty(unit_, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
        AudioUnitSetProperty(unit_, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &callback, sizeof callback);
        ready_ = AudioUnitInitialize(unit_) == noErr;
    }
    void start() {
        // Ambient: silent with the mute switch, and music of other apps goes on.
        [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryAmbient error:nil];
        [AVAudioSession.sharedInstance setActive:YES error:nil];
        if (ready_) AudioOutputUnitStart(unit_);
    }
    void stop() { if (ready_) AudioOutputUnitStop(unit_); }
private:
    static OSStatus render(void* self, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 frames, AudioBufferList* out) {
        static_cast<AudioOutput*>(self)->mixer_.mix(static_cast<int16_t*>(out->mBuffers[0].mData), (int)frames);
        return noErr;
    }
    Mixer& mixer_;
    AudioUnit unit_ = nullptr;
    bool ready_ = false;
};

// --- screen -----------------------------------------------------------------

@interface PlayLinkView : UIView
@end
@implementation PlayLinkView
+ (Class)layerClass { return CAMetalLayer.class; }
@end

@interface PlayLinkController : UIViewController <UITextFieldDelegate>
- (void)pause;
- (void)resume;
@end

@implementation PlayLinkController {
    std::unique_ptr<IosGpu> _gpu;
    std::unique_ptr<Mixer> _mixer;
    std::unique_ptr<Program> _program;
    std::unique_ptr<AudioOutput> _audio;
    System _system;
    CADisplayLink* _link;
    CMMotionManager* _motion;
    std::unique_ptr<IosCamera> _camera;
    float _scale;                           // pixels of the picture for a point of the view
    std::map<void*, int> _fingers;          // UITouch -> number
    int _maxLength;
    double _networkChecked;
    BOOL _asleep;
    UIBackgroundTaskIdentifier _task;
    NSTimer* _timer;
}

- (void)loadView { self.view = [PlayLinkView new]; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return kAbout.portrait ? UIInterfaceOrientationMaskPortrait : UIInterfaceOrientationMaskLandscape; }
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures { return UIRectEdgeAll; }        // swiping must not open the home screen

- (void)viewDidLoad {
    [super viewDidLoad];
    _task = UIBackgroundTaskInvalid;
    self.view.backgroundColor = UIColor.blackColor;
    self.view.multipleTouchEnabled = YES;

    // The assets are inside the app, put there by byo-apk or the web page; a folder in Documents works too.
    std::string documents = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject UTF8String];
    documents += "/";
    _system.saves = documents;
    _system.data = std::string(NSBundle.mainBundle.resourcePath.UTF8String) + "/" + kAbout.folder + "/";
    if (access((_system.data + "manifest.json").c_str(), R_OK) != 0) _system.data = documents + kAbout.folder + "/";
    if (access((_system.data + "manifest.json").c_str(), R_OK) != 0) return [self say:NSLocalizedString(@"NoAssets", nil)];
    _gpu = std::make_unique<IosGpu>();
    if (!_gpu->start((CAMetalLayer*)self.view.layer)) return [self say:@"Metal?"];

    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(interrupted:) name:AVAudioSessionInterruptionNotification object:nil];
    _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame)];
    _link.preferredFramesPerSecond = 60;
    _link.paused = YES;
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

// The program starts when the size of the screen is known.
- (void)start {
    _system.phone = true;
    _system.device = modelName() + ", iOS " + UIDevice.currentDevice.systemVersion.UTF8String;
    _system.language = systemLanguage();
    _system.random = [](void* to, size_t size) { arc4random_buf(to, size); };
    _system.vibrate = [](int ms) {
        static UIImpactFeedbackGenerator* tap = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
        if (ms < 100) [tap impactOccurred]; else AudioServicesPlaySystemSound(kSystemSoundID_Vibrate);
    };
    _system.pictureMemory = 256u << 20;
    if (kAbout.camera) { _camera = std::make_unique<IosCamera>(); _camera->view = self.view; _system.camera = _camera.get(); }
    if (kAbout.motion) {
        _motion = [CMMotionManager new];
        _motion.deviceMotionUpdateInterval = 1 / 60.0;
        if (_motion.deviceMotionAvailable) [_motion startDeviceMotionUpdates];
    }
    wifi(_system.ip, _system.mask);
    _mixer = std::make_unique<Mixer>();
    _mixer->load(soundFiles(_system));
    _audio = std::make_unique<AudioOutput>(*_mixer);
    _program = createProgram({_system, *_gpu, *_mixer, [] { return std::make_unique<kip::BsdUdp>(); }});
    if (!_asleep) { _audio->start(); _link.paused = NO; }
}

- (void)say:(NSString*)text {
    UILabel* label = [[UILabel alloc] initWithFrame:self.view.bounds];
    label.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    label.text = text;
    label.textColor = UIColor.whiteColor;
    label.textAlignment = NSTextAlignmentCenter;
    label.numberOfLines = 0;
    [self.view addSubview:label];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGSize size = self.view.bounds.size;
    // While the device turns the view may for a moment have the other shape.
    if (!_gpu || size.width < 1 || size.height < 1 || (size.width > size.height) == kAbout.portrait) return;
    // As many pixels as the screen has, within reason.
    const CGFloat native = self.view.window.screen.nativeScale ?: UIScreen.mainScreen.nativeScale;
    const CGFloat scale = std::min(native, 1290 / std::min(size.width, size.height));
    CAMetalLayer* layer = (CAMetalLayer*)self.view.layer;
    layer.contentsScale = scale;
    _system.width = (int)std::round(size.width * scale);
    _system.height = (int)std::round(size.height * scale);
    _scale = (float)scale;
    layer.drawableSize = CGSizeMake(_system.width, _system.height);
    const UIEdgeInsets safe = self.view.safeAreaInsets;
    _system.safeTop = (float)(safe.top * scale);
    _system.safeBottom = (float)(safe.bottom * scale);
    if (_program) _program->resized(_system); else [self start];
}

// --- frames -----------------------------------------------------------------

// The sensor has the axes of a phone held upright; the program those of the picture.
- (void)tilt:(CMDeviceMotion*)m {
    const auto way = self.view.window.windowScene.interfaceOrientation;
    auto turned = [&](double x, double y, float* to) {
        switch (way) {
        case UIInterfaceOrientationLandscapeRight: to[0] = (float)-y; to[1] = (float)x; break;     // its home button is on the right
        case UIInterfaceOrientationLandscapeLeft: to[0] = (float)y; to[1] = (float)-x; break;
        case UIInterfaceOrientationPortraitUpsideDown: to[0] = (float)-x; to[1] = (float)-y; break;
        default: to[0] = (float)x; to[1] = (float)y;
        }
    };
    Motion now;
    const CMAcceleration g = m.gravity, a = m.userAcceleration;
    turned(g.x, g.y, now.gravity);
    now.gravity[2] = (float)g.z;
    turned(g.x + a.x, g.y + a.y, now.acceleration);
    now.acceleration[2] = (float)(g.z + a.z);
    const CMRotationRate w = m.rotationRate;
    turned(w.x, w.y, now.turn);
    now.turn[2] = (float)w.z;
    _program->motion(now);
}

- (void)step {
    const double now = seconds();
    if (now - _networkChecked > 2) {        // Wi-Fi may be switched on or changed at any time
        _networkChecked = now;
        uint32_t ip = 0, mask = 0;
        if (!wifi(ip, mask)) ip = mask = 0;
        if (ip != _system.ip || mask != _system.mask) { _system.ip = ip; _system.mask = mask; _program->resized(_system); }
    }
    if (_asleep) { _program->network(now); return; }
    if (CMDeviceMotion* m = _motion.deviceMotion) [self tilt:m];
    _program->update(now);
}

- (void)frame {
    if (_asleep || !_program) return;
    @autoreleasepool {
        [self step];
        if (UIApplication.sharedApplication.idleTimerDisabled != _program->playing()) UIApplication.sharedApplication.idleTimerDisabled = _program->playing();
        if (_gpu->begin((float)_system.width, (float)_system.height, MTLViewport{0, 0, (double)_system.width, (double)_system.height, 0, 1})) {
            _program->draw();
            _gpu->end();
        }
        TextRequest request;
        if (_program->textWanted(request)) [self ask:request];
        if (_program->quitting()) [self leave];
    }
}

// Lets the console know before the app ends.
- (void)leave {
    _link.paused = YES;
    _audio->stop();
    _program->leave();
    for (double end = seconds() + 0.6; seconds() < end;) { _program->network(seconds()); usleep(10000); }
    exit(0);
}

// The system closes the sockets of a sleeping app. For the half minute it grants, the session goes on without a
// picture, so that a glance at a message does not end the game.
- (void)pause {
    if (_asleep) return;
    _asleep = YES;
    if (!_program) return;
    _link.paused = YES;
    [self letGo];
    _audio->stop();
    UIApplication* application = UIApplication.sharedApplication;
    _task = [application beginBackgroundTaskWithExpirationHandler:^{ [self stopWaiting]; }];
    if (_task != UIBackgroundTaskInvalid) _timer = [NSTimer scheduledTimerWithTimeInterval:1 / 30.0 target:self selector:@selector(step) userInfo:nil repeats:YES];
}

- (void)stopWaiting {
    [_timer invalidate];
    _timer = nil;
    if (_task != UIBackgroundTaskInvalid) [UIApplication.sharedApplication endBackgroundTask:_task];
    _task = UIBackgroundTaskInvalid;
}

- (void)resume {
    const BOOL slept = _asleep && !_timer;
    [self stopWaiting];
    _asleep = NO;
    if (!_program) return;
    if (slept) _program->wake();
    _audio->start();
    _link.paused = NO;
}

- (void)interrupted:(NSNotification*)n {
    const BOOL ended = [n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeEnded;
    dispatch_async(dispatch_get_main_queue(), ^{ if (ended && !self->_asleep && self->_audio) self->_audio->start(); });
}

// --- touch ------------------------------------------------------------------

- (void)take:(NSSet<UITouch*>*)touches down:(BOOL)down {
    if (!_program) return;
    for (UITouch* t in touches) {
        void* key = (__bridge void*)t;
        auto i = _fingers.find(key);
        if (i == _fingers.end()) {
            if (!down) continue;
            int number = 0;
            while (std::any_of(_fingers.begin(), _fingers.end(), [&](auto& f) { return f.second == number; })) ++number;
            i = _fingers.emplace(key, number).first;
        }
        const CGPoint p = [t locationInView:self.view];
        _program->touch(i->second, true, (float)p.x * _scale, (float)p.y * _scale);
    }
}
- (void)letGo {
    if (_program) for (auto& f : _fingers) _program->touch(f.second, false, 0, 0);
    _fingers.clear();
}
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self take:touches down:YES]; }
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self take:touches down:NO]; }
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self take:touches down:NO];
    if (!_program) return;
    for (UITouch* t in touches) {
        auto i = _fingers.find((__bridge void*)t);
        if (i == _fingers.end()) continue;
        _program->touch(i->second, false, 0, 0);
        _fingers.erase(i);
    }
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self letGo]; }

// --- keyboard ---------------------------------------------------------------

- (void)ask:(const TextRequest&)request {
    [self letGo];
    _maxLength = request.maxLength;
    NSString *initial = @(request.initial.c_str()), *title = @(request.title.c_str());
    const bool address = request.address;
    UIAlertController* box = [UIAlertController alertControllerWithTitle:title message:nil preferredStyle:UIAlertControllerStyleAlert];
    [box addTextFieldWithConfigurationHandler:^(UITextField* field) {
        field.text = initial;
        field.delegate = self;
        field.clearButtonMode = UITextFieldViewModeAlways;
        field.autocorrectionType = UITextAutocorrectionTypeNo;
        field.spellCheckingType = UITextSpellCheckingTypeNo;
        field.keyboardType = address ? UIKeyboardTypeNumbersAndPunctuation : UIKeyboardTypeDefault;
        field.autocapitalizationType = address ? UITextAutocapitalizationTypeNone : UITextAutocapitalizationTypeWords;
    }];
    __weak UIAlertController* weak = box;
    [box addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"Cancel", nil) style:UIAlertActionStyleCancel handler:^(UIAlertAction*) { self->_program->entered("", false); }]];
    UIAlertAction* ok = [UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
        self->_program->entered(weak.textFields.firstObject.text.UTF8String ?: "", true);
    }];
    [box addAction:ok];
    box.preferredAction = ok;
    [self presentViewController:box animated:YES completion:nil];
}

- (BOOL)textField:(UITextField*)field shouldChangeCharactersInRange:(NSRange)range replacementString:(NSString*)text {
    return !text.length || (int)(field.text.length - range.length + text.length) <= _maxLength;
}

@end

// --- app --------------------------------------------------------------------

@interface PlayLinkScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end
@implementation PlayLinkScene
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    self.window.rootViewController = [PlayLinkController new];
    [self.window makeKeyAndVisible];
}
- (void)sceneWillEnterForeground:(UIScene*)scene { [(PlayLinkController*)self.window.rootViewController resume]; }
- (void)sceneDidEnterBackground:(UIScene*)scene { [(PlayLinkController*)self.window.rootViewController pause]; }
@end

@interface PlayLinkDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation PlayLinkDelegate
- (UISceneConfiguration*)application:(UIApplication*)application configurationForConnectingSceneSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    UISceneConfiguration* c = [UISceneConfiguration configurationWithName:nil sessionRole:session.role];
    c.delegateClass = PlayLinkScene.class;
    return c;
}
@end

int main(int argc, char** argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(PlayLinkDelegate.class)); }
}
