#define SDL_MAIN_HANDLED
#import <UIKit/UIKit.h>
#import <GameController/GameController.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Display.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "Regions.h"
#include "dream/runtime/host_ext.h"
#include "dreamcomp/settings.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <unistd.h>

int army_boot_main(int, char**);
// Region selection happens in the same process before the engine starts.
void army_prepare_variant(std::vector<std::string>&) {}

static NSString *support() {
    NSString *base = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
    return [base stringByAppendingPathComponent:@"armymensh"];
}
static NSString *documents() {
    return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
}
static NSString *config(BOOL pal) {
    return [NSBundle.mainBundle pathForResource:pal ? @"armymensh_pal_probe" : @"armymensh" ofType:@"toml"];
}
static NSString *imagePath(BOOL pal) {
    return [support() stringByAppendingPathComponent:pal ? @"game-pal.chd" : @"game.chd"];
}
static BOOL installed(BOOL pal) {
    return [NSFileManager.defaultManager fileExistsAtPath:imagePath(pal)];
}
static NSString *logPath() {
    return [documents() stringByAppendingPathComponent:@"last-run.txt"];
}

@interface ArmyPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, weak) UIViewController *host;
@property(nonatomic, strong) UIStackView *panel;
@property(nonatomic, strong) UILabel *message;
@property(nonatomic, strong) UILabel *controller;
@property(nonatomic, strong) UIButton *play;
@property(nonatomic, strong) UIButton *choose;
@property(nonatomic, strong) UISegmentedControl *region;
@property(nonatomic, strong) UIButton *share;
@property(nonatomic) BOOL startGame;
@property(nonatomic) BOOL busy;
@end

@implementation ArmyPicker
- (UILabel *)label:(NSString *)text size:(CGFloat)size {
    UILabel *label = [UILabel new];
    label.text = text;
    label.textColor = [UIColor colorWithRed:0.89 green:0.92 blue:0.84 alpha:1];
    label.font = [UIFont systemFontOfSize:size weight:UIFontWeightSemibold];
    label.textAlignment = NSTextAlignmentCenter;
    label.numberOfLines = 0;
    return label;
}
- (UIButton *)button:(NSString *)title action:(SEL)action primary:(BOOL)primary {
    UIButtonConfiguration *style = [UIButtonConfiguration filledButtonConfiguration];
    style.title = title;
    style.baseForegroundColor = primary ? UIColor.blackColor : UIColor.whiteColor;
    style.baseBackgroundColor = primary ? [UIColor colorWithRed:0.77 green:0.92 blue:0.42 alpha:1]
                                       : [UIColor colorWithRed:0.18 green:0.25 blue:0.20 alpha:1];
    style.cornerStyle = UIButtonConfigurationCornerStyleMedium;
    UIButton *button = [UIButton buttonWithConfiguration:style primaryAction:nil];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    [button.heightAnchor constraintEqualToConstant:48].active = YES;
    return button;
}
- (void)show:(UIViewController *)host error:(NSString *)error {
    self.host = host;
    UIView *view = host.view;
    view.backgroundColor = [UIColor colorWithRed:0.055 green:0.095 blue:0.075 alpha:1];
    self.play = [self button:@"Play" action:@selector(launch) primary:YES];
    self.choose = [self button:@"Import CHD" action:@selector(pick) primary:NO];
    self.share = [self button:@"Share log" action:@selector(shareLog) primary:NO];
    self.share.enabled = [NSFileManager.defaultManager fileExistsAtPath:logPath()];
    self.region = [[UISegmentedControl alloc] initWithItems:@[@"USA", @"Europe"]];
    self.region.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    self.region.selectedSegmentTintColor = [UIColor colorWithRed:0.22 green:0.36 blue:0.20 alpha:1];
    [self.region addTarget:self action:@selector(regionChanged) forControlEvents:UIControlEventValueChanged];
    BOOL pal = [NSUserDefaults.standardUserDefaults boolForKey:@"europe"];
    self.region.selectedSegmentIndex = installed(pal) ? pal : installed(YES);
    self.message = [self label:@"" size:15];
    [self regionChanged];
    if (error) self.message.text = error;
    self.controller = [self label:@"" size:14];
    UILabel *title = [self label:@"Sarge’s Heroes" size:38];
    title.font = [UIFont systemFontOfSize:38 weight:UIFontWeightBlack];
    UILabel *tag = [self label:@"ARMY MEN    /    DREAMCAST" size:12];
    tag.textColor = [UIColor colorWithRed:0.77 green:0.92 blue:0.42 alpha:1];
    UIStackView *buttons = [[UIStackView alloc] initWithArrangedSubviews:@[self.choose, self.share]];
    buttons.distribution = UIStackViewDistributionFillEqually;
    buttons.spacing = 10;
    self.panel = [[UIStackView alloc] initWithArrangedSubviews:@[tag, title, self.region, self.message, self.play, buttons, self.controller]];
    if (view.bounds.size.height < 390) tag.hidden = YES;
    self.panel.axis = UILayoutConstraintAxisVertical;
    self.panel.spacing = view.bounds.size.height < 390 ? 5 : 12;
    self.panel.translatesAutoresizingMaskIntoConstraints = NO;
    [view addSubview:self.panel];
    UILayoutGuide *safe = view.safeAreaLayoutGuide;
    NSLayoutConstraint *width = [self.panel.widthAnchor constraintEqualToConstant:420];
    width.priority = UILayoutPriorityDefaultHigh;
    [NSLayoutConstraint activateConstraints:@[width,
        [self.panel.widthAnchor constraintLessThanOrEqualToAnchor:safe.widthAnchor constant:-32],
        [self.panel.centerXAnchor constraintEqualToAnchor:safe.centerXAnchor],
        [self.panel.centerYAnchor constraintEqualToAnchor:safe.centerYAnchor]]];
    [self updatePad];

}
- (void)updatePad {
    GCController *pad = GCController.controllers.firstObject;
    self.controller.text = pad ? [NSString stringWithFormat:@"Connected  •  %@", pad.vendorName ?: @"Controller"]
                               : @"Touch controls available  •  Pair a controller anytime";
}
- (void)regionChanged {
    BOOL pal = self.region.selectedSegmentIndex == 1;
    self.play.enabled = installed(pal);
    if (self.play.enabled) [NSUserDefaults.standardUserDefaults setBool:pal forKey:@"europe"];
    self.message.text = !self.play.enabled ? @"Import a USA or European CHD to begin."
        : pal ? @"English • 60 Hz preview   /   Press A at the language screen" : @"USA disc ready";
}
- (void)shareLog {
    NSURL *url = [NSURL fileURLWithPath:logPath()];
    UIActivityViewController *vc = [[UIActivityViewController alloc] initWithActivityItems:@[url] applicationActivities:nil];
    vc.popoverPresentationController.sourceView = self.share;
    vc.popoverPresentationController.sourceRect = self.share.bounds;
    [self.host presentViewController:vc animated:YES completion:nil];
}
- (void)launch {
    if (!self.busy && self.play.enabled) self.startGame = YES;
}
- (void)pick {
    if (self.busy) return;
    UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc]
        initForOpeningContentTypes:@[UTTypeData] asCopy:YES];
    picker.delegate = self;
    picker.allowsMultipleSelection = NO;
    [self.host presentViewController:picker animated:YES completion:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController *)picker didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    NSURL *url = urls.firstObject;
    if (!url || ![url.pathExtension.lowercaseString isEqualToString:@"chd"]) {
        self.message.text = @"Select a .chd disc image.";
        return;
    }
    self.busy = YES;
    self.play.enabled = self.region.enabled = self.choose.enabled = NO;
    self.message.text = @"Checking the disc…";
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            NSString *problem = nil;
            BOOL pal = NO;
            try {
                std::string result = army::ios::checkDisc(url.fileSystemRepresentation);
                pal = result == "Europe";
                if (!pal && result != "USA") problem = [NSString stringWithUTF8String:result.c_str()];
            } catch (...) { problem = @"Unable to verify the disc."; }
            if (!problem && rename(url.fileSystemRepresentation, imagePath(pal).fileSystemRepresentation) != 0)
                problem = @"Import failed. Check storage and try again.";
            if (!problem) {
                NSURL *installedURL = [NSURL fileURLWithPath:imagePath(pal)];
                [installedURL setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
            }
            dispatch_async(dispatch_get_main_queue(), ^{
                self.busy = NO;
                self.choose.enabled = self.region.enabled = YES;
                if (!problem) self.region.selectedSegmentIndex = pal;
                [self regionChanged];
                if (problem) self.message.text = problem;
            });
        }
    });
}
@end

static int runGame(BOOL pal, int width, int height) {
    if (!config(pal)) return 2;
    if (FILE *fp = fopen(logPath().fileSystemRepresentation, "w")) {
        dup2(fileno(fp), STDERR_FILENO);
        dup2(fileno(fp), STDOUT_FILENO);
        fclose(fp);
    }
    army::ios::selectRegion(pal);
    auto& controls = dream::host::host_controls();
    controls = {};
    const float aspect = army::ios::displayAspect(width, height);
    controls.window_aspect = [aspect] { return aspect; };
    fprintf(stderr, "iOS: %s surface %dx%d, display aspect %.4f\n",
            pal ? "Europe" : "USA", width, height, aspect);
    std::string docs = documents().fileSystemRepresentation;
    std::string data = support().fileSystemRepresentation;
    dreamcomp::Settings saved;
    saved.load(data + "/settings.ini");
    // Pipelines and vertex bindings must use the same layout for the entire session.
    const bool optimize = saved.get("ios_frame_optimizations", "true") != "false";
    setenv("DREAM_IOS_FRAME_OPTS", optimize ? "1" : "0", 1);
    const bool async = saved.get("ios_async_present", "true") != "false";
    setenv("DREAM_IOS_ASYNC_PRESENT", async ? "1" : "0", 1);
    const bool batch = saved.get("ios_batch_geometry", "true") != "false";
    setenv("DREAM_BATCH_STRIPS", batch ? "1" : "0", 1);
    fprintf(stderr, "iOS: geometry batching %s\n", batch ? "on" : "off");
    std::vector<std::string> args = {NSBundle.mainBundle.executablePath.fileSystemRepresentation,
        "--no-launcher", "--window", "--fullscreen", "--config", config(pal).fileSystemRepresentation,
        "--disc", imagePath(pal).fileSystemRepresentation, "--vmu", docs + (pal ? "/vmu_pal_a1.bin" : "/vmu_a1.bin"),
        "--settings", data + "/settings.ini", "--set", "fullscreen=true",
        "--set", "scale=" + saved.get("scale", "1"), "--set", "fps=" + saved.get("fps", "60"),
        "--set", "controller_mode=" + saved.get("controller_mode", "modern")};
    std::vector<char*> argv;
    for (auto &arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    const int status = army_boot_main(static_cast<int>(args.size()), argv.data());
    controls = {};
    fflush(nullptr);
    return status;
}

static int SDLCALL launch(int, char **) {
    @autoreleasepool {
        [NSFileManager.defaultManager createDirectoryAtPath:support() withIntermediateDirectories:YES
                                               attributes:nil error:nil];
        setvbuf(stdout, nullptr, _IONBF, 0);
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
        NSString *error = nil;
        for (;;) @autoreleasepool {
            SDL_Window *window = SDL_CreateWindow("Sarge's Heroes", 960, 720, SDL_WINDOW_FULLSCREEN);
            if (!window) { fprintf(stderr, "Launcher: %s\n", SDL_GetError()); return 1; }
            UIWindow *native = (__bridge UIWindow *)SDL_GetPointerProperty(
                SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
            if (!native.rootViewController) return 1;
            ArmyPicker *menu = [ArmyPicker new];
            [menu show:native.rootViewController error:error];
            SDL_Gamepad *pad = nullptr;
            Uint64 next = 0;
            while (!menu.startGame) {
                @autoreleasepool {
                    if (!pad && SDL_HasGamepad()) {
                        SDL_JoystickID *ids = SDL_GetGamepads(nullptr);
                        if (ids && *ids) pad = SDL_OpenGamepad(*ids);
                        SDL_free(ids);
                    }
                    SDL_Event event;
                    while (SDL_PollEvent(&event)) {
                        if (event.type == SDL_EVENT_QUIT) return 0;
                        if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pad && !SDL_GamepadConnected(pad)) {
                            SDL_CloseGamepad(pad);
                            pad = nullptr;
                        }
                        if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && !menu.host.presentedViewController && !menu.busy) {
                            if (event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) [menu launch];
                            if (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ||
                                event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                                menu.region.selectedSegmentIndex = event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
                                [menu regionChanged];
                            }
                        }
                    }
                    if (SDL_GetTicks() >= next) { [menu updatePad]; next = SDL_GetTicks() + 750; }
                    SDL_Delay(10);
                }
            }
            // Capture the actual display before destroying the launcher's window.
            // This fullscreen build does not use the desktop overlay's resize callbacks.
            int width = 0, height = 0;
            if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0) {
                const CGRect bounds = native.screen.nativeBounds;
                width = static_cast<int>(bounds.size.width);
                height = static_cast<int>(bounds.size.height);
            }
            if (pad) SDL_CloseGamepad(pad);
            const BOOL pal = menu.region.selectedSegmentIndex == 1;
            [menu.panel removeFromSuperview];
            SDL_DestroyWindow(window);
            SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
            int result = runGame(pal, width, height);
            error = result ? @"Game stopped. See last-run.txt in Files." : nil;
        }
    }
}
extern "C" __attribute__((visibility("default"))) int army_ios_run(int argc, char **argv) {
    return SDL_RunApp(argc, argv, launch, nullptr);
}
