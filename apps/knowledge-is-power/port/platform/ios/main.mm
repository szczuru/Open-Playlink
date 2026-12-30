// iOS front end: Metal puts the screens together (ios_gpu.h), touch, the system keyboard, BSD sockets and RemoteIO.
#include "../common/app.hpp"

#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <UIKit/UIKit.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/utsname.h>

#import "ios_camera.h"
#import "ios_gpu.h"

using namespace kip;

// --- system services --------------------------------------------------------

static double seconds() { return CACurrentMediaTime(); }

static void onAllCores(int parts, const std::function<void(int)>& work) {
    const std::function<void(int)>* w = &work;
    dispatch_apply((size_t)parts, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t i) { (*w)((int)i); });
}

// The languages of the game are named like "pl", "en-us" or "pt-br".
static std::string systemLanguage() {
    NSString* name = NSLocale.preferredLanguages.firstObject ?: @"en";
    NSLocale* locale = [NSLocale localeWithLocaleIdentifier:name];
    const std::string language = locale.languageCode.UTF8String ?: "en", country = locale.countryCode.UTF8String ?: "";
    if (language == "nb" || language == "nn") return "no";
    if (language == "en" && country == "US") return "en-us";
    if (language == "pt" && country == "BR") return "pt-br";
    if (language == "es" && !country.empty() && country != "ES") return "es-mx";
    return language;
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

@interface KipView : UIView
@end
@implementation KipView
+ (Class)layerClass { return CAMetalLayer.class; }
@end

@interface KipController : UIViewController <UITextFieldDelegate>
- (void)pause;
- (void)resume;
@end

@implementation KipController {
    std::unique_ptr<IosGpu> _gpu;
    std::unique_ptr<IosCamera> _camera;
    std::unique_ptr<App> _app;
    std::unique_ptr<AudioOutput> _audio;
    CADisplayLink* _link;
    CGRect _picture;                        // where the 16:9 picture lies in the view, in points
    float _width, _height;                  // of the canvas
    std::map<void*, int> _fingers;          // UITouch -> number
    Pointer::Touches _touches;
    std::string _model, _system;
    int _maxLength;
    double _networkChecked;
    BOOL _asleep;
    UIBackgroundTaskIdentifier _task;
    NSTimer* _timer;
}

- (void)loadView { self.view = [KipView new]; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures { return UIRectEdgeAll; }        // wiping must not open the home screen

- (void)viewDidLoad {
    [super viewDidLoad];
    _task = UIBackgroundTaskInvalid;
    self.view.backgroundColor = UIColor.blackColor;
    self.view.multipleTouchEnabled = YES;

    // The assets are inside the app, put there by byo-apk or the web page; a folder in Documents works too.
    std::string documents = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject UTF8String];
    documents += "/";
    std::string assets = std::string(NSBundle.mainBundle.resourcePath.UTF8String) + "/" KIP_DATA "/";
    if (access((assets + "manifest.json").c_str(), R_OK) != 0) assets = documents + KIP_DATA "/";
    bool usable = access((assets + "manifest.json").c_str(), R_OK) == 0;
#if TARGET_OS_SIMULATOR
    const char* font = getenv("KIP_FONT");      // for a test without the assets, with any font of the computer
    usable |= font != nullptr;
#endif
    _gpu = std::make_unique<IosGpu>();
    if (!usable) return [self say:NSLocalizedString(@"NoAssets", nil)];
    if (!_gpu->start((CAMetalLayer*)self.view.layer)) return [self say:@"Metal?"];

    // As many pixels as the picture has on this screen, within reason.
    const CGSize native = UIScreen.mainScreen.nativeBounds.size;
    const CGFloat wide = std::max(native.width, native.height), high = std::min(native.width, native.height);
    _height = (float)std::clamp(std::floor(std::min(high, wide * 9 / 16) / 9) * 9, (CGFloat)540, (CGFloat)1206);
    _width = _height * 16 / 9;

    _model = modelName();
    _system = std::string("iOS ") + UIDevice.currentDevice.systemVersion.UTF8String;
    _camera = std::make_unique<IosCamera>();
    _camera->view = self.view;
    App::Platform p{assets, documents, (int)_width, (int)_height, _model.c_str(), _system.c_str(), systemLanguage(), 0,
                    seconds, [](void* to, size_t size) { arc4random_buf(to, size); }, onAllCores, _gpu.get(), _camera.get()};
    _app = std::make_unique<App>(p);
    _app->canvas.imageBudget = 200u << 20;
    static_cast<GpuCanvas&>(_app->canvas).textureBudget = 192u << 20;
#if TARGET_OS_SIMULATOR
    static NSData* data;
    if (font && (data = [NSData dataWithContentsOfFile:@(font)])) _app->canvas.addFallbackFont((const uint8_t*)data.bytes, data.length);
#endif
    _app->preload();
    _audio = std::make_unique<AudioOutput>(_app->mixer);

    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(interrupted:) name:AVAudioSessionInterruptionNotification object:nil];
    _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame)];
    _link.preferredFramesPerSecond = 60;
    _link.paused = YES;
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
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
    const CGFloat scale = self.view.window.screen.nativeScale ?: UIScreen.mainScreen.nativeScale;
    CAMetalLayer* layer = (CAMetalLayer*)self.view.layer;
    layer.contentsScale = scale;
    if (size.width >= 1 && size.height >= 1) layer.drawableSize = CGSizeMake(std::round(size.width * scale), std::round(size.height * scale));
    const CGFloat w = std::min(size.width, size.height * 16 / 9), h = w * 9 / 16;
    _picture = CGRectMake((size.width - w) / 2, (size.height - h) / 2, w, h);
}

// --- frames -----------------------------------------------------------------

- (void)step {
    const double now = seconds();
    if (now - _networkChecked > 2) {        // Wi-Fi may be switched on or changed at any time
        _networkChecked = now;
        uint32_t ip = 0, mask = 0;
        if (wifi(ip, mask)) _app->discovery.sweep(ip, mask); else _app->discovery.sweep(0, 0);
    }
    _app->update(now);
}

- (void)frame {
    if (_asleep) return;
    @autoreleasepool {
        [self step];
        if (UIApplication.sharedApplication.idleTimerDisabled != _app->playing()) UIApplication.sharedApplication.idleTimerDisabled = _app->playing();
        const CGSize size = ((CAMetalLayer*)self.view.layer).drawableSize;
        const CGFloat k = self.view.bounds.size.width > 0 ? size.width / self.view.bounds.size.width : 0;
        const MTLViewport area{_picture.origin.x * k, _picture.origin.y * k, _picture.size.width * k, _picture.size.height * k, 0, 1};
        if (area.width >= 1 && area.height >= 1 && _gpu->begin(_width, _height, area)) {
            _app->draw(nullptr, 0);
            _gpu->end();
        }
        App::TextRequest request;
        if (_app->textWanted(request)) [self ask:request];
        if (_app->quitting()) [self leave];
    }
}

// Tells the console that this player is gone before the app ends.
- (void)leave {
    _link.paused = YES;
    _audio->stop();
    _app->client.leave();
    for (double end = seconds() + 0.6; seconds() < end;) { _app->client.tick(seconds()); usleep(10000); }
    exit(0);
}

// The system closes the sockets of a sleeping app. For the half minute it grants, the session goes on without a
// picture, so that a glance at a message does not end the game.
- (void)pause {
    if (!_app || _asleep) return;
    _asleep = YES;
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
    if (!_app) return;
    const BOOL slept = _asleep && !_timer;
    [self stopWaiting];
    if (slept) _app->wake();
    _asleep = NO;
    _audio->start();
    _link.paused = NO;
}

- (void)interrupted:(NSNotification*)n {
    const BOOL ended = [n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeEnded;
    dispatch_async(dispatch_get_main_queue(), ^{ if (ended && !self->_asleep) self->_audio->start(); });
}

// --- touch ------------------------------------------------------------------

- (void)take:(NSSet<UITouch*>*)touches down:(BOOL)down {
    if (!_app) return;
    for (UITouch* t in touches) {
        void* key = (__bridge void*)t;
        auto i = _fingers.find(key);
        if (i == _fingers.end()) {
            if (!down) continue;
            int number = 1;
            while (_touches.count(number)) ++number;
            i = _fingers.emplace(key, number).first;
        }
        const CGPoint p = [t locationInView:self.view];
        _touches[i->second] = {(float)std::clamp((p.x - _picture.origin.x) / _picture.size.width * 1920, (CGFloat)0, (CGFloat)1919),
                               (float)std::clamp((p.y - _picture.origin.y) / _picture.size.height * 1080, (CGFloat)0, (CGFloat)1079)};
    }
    _app->pointer.touch(_app->ui, _touches);
}
- (void)letGo {
    _fingers.clear();
    _touches.clear();
    if (_app) _app->pointer.reset(_app->ui);
}
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self take:touches down:YES]; }
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self take:touches down:NO]; }
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self take:touches down:NO];
    if (!_app) return;
    for (UITouch* t in touches) {
        auto i = _fingers.find((__bridge void*)t);
        if (i == _fingers.end()) continue;
        _touches.erase(i->second);
        _fingers.erase(i);
    }
    _app->pointer.touch(_app->ui, _touches);
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [self letGo]; }

// --- keyboard ---------------------------------------------------------------

- (void)ask:(const App::TextRequest&)request {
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
    [box addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"Cancel", nil) style:UIAlertActionStyleCancel handler:^(UIAlertAction*) { self->_app->ui.entered(""); }]];
    UIAlertAction* ok = [UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
        self->_app->ui.entered(weak.textFields.firstObject.text.UTF8String ?: "");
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

@interface KipScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end
@implementation KipScene
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    self.window.rootViewController = [KipController new];
    [self.window makeKeyAndVisible];
}
- (void)sceneWillEnterForeground:(UIScene*)scene { [(KipController*)self.window.rootViewController resume]; }
- (void)sceneDidEnterBackground:(UIScene*)scene { [(KipController*)self.window.rootViewController pause]; }
@end

@interface KipDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation KipDelegate
- (UISceneConfiguration*)application:(UIApplication*)application configurationForConnectingSceneSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    UISceneConfiguration* c = [UISceneConfiguration configurationWithName:nil sessionRole:session.role];
    c.delegateClass = KipScene.class;
    return c;
}
@end

int main(int argc, char** argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(KipDelegate.class)); }
}
