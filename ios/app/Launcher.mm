#define SDL_MAIN_HANDLED
#import <UIKit/UIKit.h>
#import <GameController/GameController.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Display.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "dream/runtime/gdrom/disc.h"
#include "dream/runtime/sha1.h"
#include "dream/translator/config/game_config.h"
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>

int army_boot_main(int, char**);
// The iOS target accepts only USA images, verified before import and again by boot.
void army_prepare_variant(std::vector<std::string>&) {}

static NSString *support() {
    NSString *base = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
    return [base stringByAppendingPathComponent:@"armymensh"];
}
static NSString *documents() {
    return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
}
static NSString *config() {
    return [NSBundle.mainBundle pathForResource:@"armymensh" ofType:@"toml"];
}
static NSString *imagePath() { return [support() stringByAppendingPathComponent:@"game.chd"]; }

static NSString *checkDisc(NSString *path) {
    try {
        std::string error;
        dream::translator::GameConfig cfg;
        if (!config() || !dream::translator::load_game_config(config().fileSystemRepresentation, cfg, error))
            return @"Missing or invalid game configuration.";
        auto disc = dream::gdrom::open_disc(path.fileSystemRepresentation, error);
        std::vector<std::uint8_t> bytes;
        if (!disc || !dream::gdrom::read_root_file(*disc, "", bytes) || bytes.empty())
            return @"Could not read the boot file. Choose a Dreamcast CHD.";
        if (!cfg.accepts_boot_sha1(dream::sha1_hex(bytes.data(), bytes.size())))
            return @"Unsupported disc. This prototype requires the USA version.";
        return nil;
    } catch (...) {
        return @"Could not verify the CHD. Check the file and try again.";
    }
}

@interface ArmyPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, weak) UIViewController *host;
@property(nonatomic, strong) UIStackView *panel;
@property(nonatomic, strong) UILabel *message;
@property(nonatomic, strong) UILabel *controller;
@property(nonatomic, strong) UIButton *play;
@property(nonatomic, strong) UIButton *choose;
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
    self.choose = [self button:@"Import USA CHD" action:@selector(pick) primary:NO];
    BOOL ready = [NSFileManager.defaultManager fileExistsAtPath:imagePath()];
    self.play.enabled = ready;
    self.message = [self label:error ?: (ready ? @"USA disc ready" : @"Choose your USA Dreamcast disc to begin.") size:16];
    self.controller = [self label:@"" size:14];
    UILabel *title = [self label:@"Sarge’s Heroes" size:38];
    title.font = [UIFont systemFontOfSize:38 weight:UIFontWeightBlack];
    UILabel *tag = [self label:@"ARMY MEN    /    USA     •     iOS PROTOTYPE" size:12];
    tag.textColor = [UIColor colorWithRed:0.77 green:0.92 blue:0.42 alpha:1];
    self.panel = [[UIStackView alloc] initWithArrangedSubviews:@[tag, title, self.message, self.play, self.choose, self.controller]];
    self.panel.axis = UILayoutConstraintAxisVertical;
    self.panel.spacing = 12;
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
                               : @"Pair a controller in Bluetooth settings to play.";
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
    self.play.enabled = self.choose.enabled = NO;
    self.message.text = @"Checking the disc…";
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            NSString *problem = checkDisc(url.path);
            // The picker gives us an app-owned copy. Rename it atomically, so a
            // bad image or failed import cannot overwrite the existing disc.
            if (!problem && rename(url.fileSystemRepresentation, imagePath().fileSystemRepresentation) != 0)
                problem = @"Import failed. Check storage and try again.";
            if (!problem) {
                NSURL *installed = [NSURL fileURLWithPath:imagePath()];
                [installed setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
            }
            dispatch_async(dispatch_get_main_queue(), ^{
                self.busy = NO;
                self.choose.enabled = YES;
                self.play.enabled = [NSFileManager.defaultManager fileExistsAtPath:imagePath()];
                self.message.text = problem ?: @"USA disc ready";
            });
        }
    });
}
@end

static int runGame(int width, int height) {
    const std::string aspect = army::ios::launchAspect(width, height);
    fprintf(stderr, "iOS: launcher surface %dx%d, requested aspect %s\n",
            width, height, aspect.c_str());
    std::string docs = documents().fileSystemRepresentation;
    std::string data = support().fileSystemRepresentation;
    std::vector<std::string> args = {NSBundle.mainBundle.executablePath.fileSystemRepresentation,
        "--no-launcher", "--window", "--fullscreen", "--aspect", aspect,
        "--config", config().fileSystemRepresentation,
        "--disc", imagePath().fileSystemRepresentation, "--vmu", docs + "/vmu_a1.bin",
        "--settings", data + "/settings.ini"};
    if (![[NSFileManager defaultManager] fileExistsAtPath:[support() stringByAppendingPathComponent:@"settings.ini"]])
        args.insert(args.end(), {"--set", "scale=1", "--set", "fps=60", "--set", "controller_mode=modern"});
    std::vector<char*> argv;
    for (auto &arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    return army_boot_main(static_cast<int>(args.size()), argv.data());
}

static int SDLCALL launch(int, char **) {
    @autoreleasepool {
        [NSFileManager.defaultManager createDirectoryAtPath:support() withIntermediateDirectories:YES
                                               attributes:nil error:nil];
        NSString *log = [documents() stringByAppendingPathComponent:@"last-run.txt"];
        if (FILE *fp = fopen(log.fileSystemRepresentation, "w")) {
            dup2(fileno(fp), STDERR_FILENO);
            dup2(fileno(fp), STDOUT_FILENO);
            fclose(fp);
            setvbuf(stdout, nullptr, _IONBF, 0);
        }
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
        NSString *error = nil;
        for (;;) {
            SDL_Window *window = SDL_CreateWindow("Sarge's Heroes", 960, 720, SDL_WINDOW_FULLSCREEN);
            if (!window) { fprintf(stderr, "Launcher: %s\n", SDL_GetError()); return 1; }
            UIWindow *native = (__bridge UIWindow *)SDL_GetPointerProperty(
                SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
            if (!native.rootViewController) return 1;
            ArmyPicker *menu = [ArmyPicker new];
            [menu show:native.rootViewController error:error];
            Uint64 next = 0;
            while (!menu.startGame) {
                @autoreleasepool {
                    SDL_Event event;
                    while (SDL_PollEvent(&event)) {
                        if (event.type == SDL_EVENT_QUIT) return 0;
                        if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                            event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH && !menu.host.presentedViewController)
                            [menu launch];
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
            [menu.panel removeFromSuperview];
            SDL_DestroyWindow(window);
            SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
            int result = runGame(width, height);
            error = result ? @"Game stopped. See last-run.txt in Files." : nil;
        }
    }
}
extern "C" __attribute__((visibility("default"))) int army_ios_run(int argc, char **argv) {
    return SDL_RunApp(argc, argv, launch, nullptr);
}
