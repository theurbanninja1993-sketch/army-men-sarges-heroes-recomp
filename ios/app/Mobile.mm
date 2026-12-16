#import "TouchView.h"
#import <GameController/GameController.h>
#include "mobile_input.h"
#include "dream/runtime/host_ext.h"
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
#include <SDL3/SDL.h>

namespace dreamcomp { void apply_mobile_settings(); }
using namespace army::mobile;
// The iOS event loop owns UIKit. The guest polls a separate event queue, even
// when paused. Only send work back for panel actions, never for analog motion.
static std::atomic<bool> panelAction{false};
using Prefs = NSMutableDictionary<NSString *,NSString *>;
static UIColor *accent() { return [UIColor colorWithRed:.78 green:.92 blue:.50 alpha:1]; }
static UIColor *surface() { return [UIColor colorWithRed:.105 green:.158 blue:.133 alpha:1]; }
static NSString *readValue(NSString *key, NSString *fallback) {
    auto s = dreamcomp::settings().get(key.UTF8String, fallback.UTF8String);
    return [NSString stringWithUTF8String:s.c_str()] ?: fallback;
}
static Prefs *preferences() {
    Prefs *values = [@{@"touch_controls":@"auto", @"touch_mode":@"classic", @"controller_mode":@"modern",
        @"modern_facing":@"aim_view", @"touch_opacity":@"65", @"touch_size":@"100", @"rumble":@"100", @"scale":@"1",
        @"aspect":@"expanded", @"hud_layout":@"edges", @"sharp_2d":@"true", @"ios_batch_geometry":@"true",
        @"volume":@"100", @"clip":@"hard", @"fps":@"60", @"frame_timing":@"display", @"ios_async_present":@"true",
        @"ios_frame_optimizations":@"true",
        @"touch_layout_modern_compact":@"default", @"touch_layout_modern_wide":@"default",
        @"touch_layout_classic_compact":@"default", @"touch_layout_classic_wide":@"default"} mutableCopy];
    for (NSString *key in values.allKeys) values[key] = readValue(key,values[key]);
    return values;
}
static UIButton *action(NSString *title,id target,SEL selector,BOOL primary=NO) {
    UIButtonConfiguration *style = [UIButtonConfiguration filledButtonConfiguration];
    style.baseBackgroundColor = primary ? accent() : [UIColor colorWithWhite:1 alpha:.10];
    style.baseForegroundColor = primary ? UIColor.blackColor : UIColor.whiteColor;
    style.cornerStyle = UIButtonConfigurationCornerStyleMedium;
    style.title = title;
    style.contentInsets = NSDirectionalEdgeInsetsMake(7,8,7,8);
    UIButton *button = [UIButton buttonWithConfiguration:style primaryAction:nil];
    [button addTarget:target action:selector forControlEvents:UIControlEventTouchUpInside];
    return button;
}
static UILabel *textLabel(NSString *value,CGFloat size) {
    UILabel *label = [UILabel new];
    label.text = value;
    label.textColor = UIColor.whiteColor;
    label.font = [UIFont systemFontOfSize:size weight:UIFontWeightSemibold];
    label.adjustsFontSizeToFitWidth = YES;
    label.minimumScaleFactor = .72;
    return label;
}
static UIStackView *bar(NSArray<UIView *> *items) {
    UIStackView *view = [[UIStackView alloc] initWithArrangedSubviews:items];
    view.spacing = 8;
    view.distribution = UIStackViewDistributionFillEqually;
    return view;
}

@interface ArmyOverlay : UIView
- (void)activate;
- (void)openPanel;
- (BOOL)handle:(const SDL_Event&)event;
- (void)tick;
- (void)stop;
@end

@implementation ArmyOverlay {
    ArmyTouchView *_pad;
    UIView *_panel;
    UISegmentedControl *_tabs;
    UIScrollView *_scroll;
    UIStackView *_items, *_footer, *_tools;
    UILabel *_title, *_hint;
    Prefs *_draft, *_editor;
    NSMutableArray<NSArray *> *_rows;
    UIButton *_exitButton;
    NSInteger _focus;
    BOOL _low, _exit, _applying, _quitting;
}
- (void)activate {
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    _pad = [[ArmyTouchView alloc] initWithFrame:self.bounds];
    _pad.autoresizingMask = self.autoresizingMask;
    [self addSubview:_pad];
    __weak ArmyOverlay *weak = self;
    _pad.openSettings = ^{ [weak openPanel]; };
    _pad.onDrag = ^(BOOL dragging){ [weak setDragging:dragging]; };
    _pad.moveToolbar = ^(CGFloat y, CGFloat r){ [weak avoidControl:y radius:r]; };
    [_pad configure:preferences() editing:NO];
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [center addObserver:self selector:@selector(padsChanged:) name:GCControllerDidConnectNotification object:nil];
    [center addObserver:self selector:@selector(padsChanged:) name:GCControllerDidDisconnectNotification object:nil];
    [center addObserver:self selector:@selector(background:) name:UIApplicationWillResignActiveNotification object:nil];
}
- (void)setDragging:(BOOL)dragging { _tools.hidden = dragging; }
- (void)avoidControl:(CGFloat)y radius:(CGFloat)r {
    if (_tools && fabs(CGRectGetMidY(_tools.frame)-y) < r+CGRectGetHeight(_tools.frame)/2) [self moveTools];
}
- (void)padsChanged:(NSNotification *)note {
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!self.superview) return;
        if (!paused) [self->_pad configure:preferences() editing:NO];
    });
}
- (void)background:(NSNotification *)note {
    [_pad resetTouches];
    if (!paused) [self openPanel];
}
- (void)stop {
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [_pad resetTouches];
    [NSObject cancelPreviousPerformRequestsWithTarget:_pad];
    [self removeFromSuperview];
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGRect area = UIEdgeInsetsInsetRect(self.bounds,self.safeAreaInsets);
    CGFloat w=MIN(640.,area.size.width-20), h=MIN(522.,area.size.height-12);
    if (_panel) {
        _panel.frame = CGRectMake(CGRectGetMidX(area)-w/2,CGRectGetMidY(area)-h/2,w,h);
        _title.frame = CGRectMake(18,9,w-36,26);
        _tabs.frame = CGRectMake(14,43,w-28,34);
        _scroll.frame = CGRectMake(14,84,w-28,MAX(40.,h-171));
        _items.frame = CGRectMake(0,0,w-28,_rows.count*54);
        _scroll.contentSize = _items.bounds.size;
        _hint.frame = CGRectMake(16,h-84,w-32,22);
        _footer.frame = CGRectMake(14,h-55,w-28,43);
    }
    if (_tools) {
        CGFloat tw = MIN(565.,area.size.width-20);
        _tools.frame = CGRectMake(CGRectGetMidX(area)-tw/2,
            CGRectGetMidY(area)+(_low?.22:-.22)*area.size.height-25,tw,50);
    }
}
- (void)openPanel {
    if (paused || _quitting) return;
    paused = true;
    [_pad resetTouches];
    _pad.hidden = YES;
    _draft = preferences();
    _draft[@"controller_mode_p1"] = @"inherit";
    _panel = [UIView new];
    _panel.backgroundColor = surface();
    _panel.layer.cornerRadius = 20;
    _panel.layer.borderColor = [UIColor colorWithWhite:1 alpha:.14].CGColor;
    _panel.layer.borderWidth = 1;
    self.backgroundColor = [UIColor colorWithWhite:0 alpha:.60];
    [self addSubview:_panel];
    _title = textLabel(@"Settings",21);
    _tabs = [[UISegmentedControl alloc] initWithItems:@[@"Controls",@"Graphics",@"Sound",@"General"]];
    _tabs.selectedSegmentIndex = 0;
    _tabs.selectedSegmentTintColor = [UIColor colorWithRed:.27 green:.40 blue:.19 alpha:1];
    [_tabs addTarget:self action:@selector(buildRows) forControlEvents:UIControlEventValueChanged];
    _scroll = [UIScrollView new];
    _scroll.delaysContentTouches = NO;
    _hint = textLabel(@"",13);
    _hint.textColor = [UIColor colorWithWhite:1 alpha:.76];
    _exitButton = action(@"Exit game",self,@selector(exitGame));
    _footer = bar(@[_exitButton,action(@"Cancel",self,@selector(cancel)),
                    action(@"Apply & resume",self,@selector(apply),YES)]);
    for (UIView *v in @[_title,_tabs,_scroll,_hint,_footer]) [_panel addSubview:v];
    [self buildRows];
}
- (void)add:(NSString *)key name:(NSString *)name options:(NSString *)options labels:(NSString *)labels {
    [_rows addObject:@[key,name,[options componentsSeparatedByString:@"|"],[labels componentsSeparatedByString:@"|"]]];
}
- (void)percent:(NSString *)key name:(NSString *)name from:(int)low to:(int)high {
    NSMutableArray *values = [NSMutableArray new], *labels = [NSMutableArray new];
    for (int v=low;v<=high;v+=5) {
        [values addObject:@(v).stringValue];
        [labels addObject:[NSString stringWithFormat:@"%d%%",v]];
    }
    [_rows addObject:@[key,name,values,labels]];
}
- (void)buildRows {
    _focus = 0;
    _rows = [NSMutableArray new];
    _hint.text = @"L1 / R1   Tabs      •      D-pad   Adjust      •      Start   Apply";
    switch (_tabs.selectedSegmentIndex) {
        case 0:
            [self add:@"touch_controls" name:@"Touch controls" options:@"auto|on|off" labels:@"Auto|On|Off"];
            [self add:@"touch_mode" name:@"Touch layout" options:@"classic|modern" labels:@"Classic|Modern"];
            [self add:@"modern_facing" name:@"Modern facing" options:@"aim_view|fire_view|aim_sarge"
                labels:@"1 · Aim to view|2 · Fire to view|3 · Aim to Sarge"];
            [self add:@"edit" name:@"Edit touch layout" options:@"" labels:@"Move buttons"];
            [self percent:@"touch_opacity" name:@"Touch opacity" from:20 to:100];
            [self percent:@"touch_size" name:@"Touch size" from:80 to:115];
            [self add:@"controller_mode" name:@"Controller layout" options:@"classic|modern" labels:@"Classic|Modern"];
            [self percent:@"rumble" name:@"Controller rumble" from:0 to:100];
            break;
        case 1:
            [self add:@"scale" name:@"Resolution" options:@"1|2|3|4|5|6|7|8" labels:@"1×|2×|3×|4×|5×|6×|7×|8×"];
            [self add:@"aspect" name:@"Aspect ratio" options:@"original|expanded" labels:@"Original 4:3|Expanded"];
            [self add:@"hud_layout" name:@"HUD layout" options:@"center|edges" labels:@"Centered|Edges"];
            [self add:@"sharp_2d" name:@"Sharp 2D graphics" options:@"true|false" labels:@"On|Off"];
            [self add:@"ios_batch_geometry" name:@"Batch geometry" options:@"true|false" labels:@"On|Off"];
            _hint.text = @"Expanded fits up to 16:9. Batch geometry changes take effect on the next game launch.";
            break;
        case 2:
            [self percent:@"volume" name:@"Master volume" from:0 to:100];
            [self add:@"clip" name:@"Loud sounds" options:@"hard|soft" labels:@"Original|Softened"];
            break;
        case 3:
            [self add:@"fps" name:@"Frame rate" options:@"60|auto|120" labels:@"60|Auto|120"];
            [self add:@"frame_timing" name:@"Frame timing" options:@"display|exact" labels:@"Match display|Exact 59.94 Hz"];
            [self add:@"ios_frame_optimizations" name:@"Frame optimizations" options:@"true|false" labels:@"On|Off"];
            [self add:@"ios_async_present" name:@"Async presentation" options:@"true|false" labels:@"On|Off"];
            _hint.text = @"Changes here take effect the next time you start the game from Play.";
            break;
    }
    [_items removeFromSuperview];
    _items = [UIStackView new];
    _items.axis = UILayoutConstraintAxisVertical;
    _items.spacing = 5;
    _items.distribution = UIStackViewDistributionFillEqually;
    [_scroll addSubview:_items];
    _scroll.contentOffset = CGPointZero;
    for (NSInteger i=0; i<(NSInteger)_rows.count; ++i) {
        NSArray *row = _rows[i];
        UIButton *minus = action(@"−",self,@selector(adjust:));
        UIButton *value = action(@"",self,@selector(adjust:));
        UIButton *plus = action(@"+",self,@selector(adjust:));
        minus.tag = -1-i; plus.tag = value.tag = i+1;
        [minus.widthAnchor constraintEqualToConstant:44].active = YES;
        [plus.widthAnchor constraintEqualToConstant:44].active = YES;
        [value.widthAnchor constraintEqualToConstant:154].active = YES;
        value.titleLabel.adjustsFontSizeToFitWidth = YES;
        value.titleLabel.minimumScaleFactor = .72;
        UIStackView *line = [[UIStackView alloc] initWithArrangedSubviews:@[textLabel(row[1],16),minus,value,plus]];
        line.spacing = 6;
        line.layoutMargins = UIEdgeInsetsMake(4,10,4,6);
        line.layoutMarginsRelativeArrangement = YES;
        line.layer.cornerRadius = 10;
        if ([row[0] isEqualToString:@"edit"]) { plus.enabled = minus.enabled = NO; plus.alpha = minus.alpha = 0; }
        [_items addArrangedSubview:line];
    }
    [self setNeedsLayout];
    [self layoutIfNeeded];
    [self refreshRows];
}
- (void)refreshRows {
    for (NSInteger i=0;i<(NSInteger)_rows.count;++i) {
        NSArray *row = _rows[i];
        UIStackView *line = (UIStackView *)_items.arrangedSubviews[i];
        NSInteger selected = [row[2] indexOfObject:_draft[row[0]] ?: @""];
        if (selected == NSNotFound) selected = 0;
        UIButton *value = (UIButton *)line.arrangedSubviews[2];
        UIButtonConfiguration *style = value.configuration;
        style.title = row[3][selected];
        style.baseForegroundColor = i==_focus ? accent() : UIColor.whiteColor;
        value.configuration = style;
        line.backgroundColor = [UIColor colorWithWhite:1 alpha:i==_focus?.125:.035];
    }
    if (_tabs.selectedSegmentIndex == 0) {
        _hint.text = @"L1 / R1   Tabs      •      D-pad   Adjust      •      Start   Apply";
        if (_focus < (NSInteger)_rows.count && [_rows[_focus][0] isEqualToString:@"modern_facing"]) {
            NSString *style = _draft[@"modern_facing"];
            _hint.text = [style isEqualToString:@"aim_sarge"] ? @"Fire where Sarge faces. Aim turns the camera to follow him." :
                [style isEqualToString:@"aim_view"] ? @"Fire where Sarge faces. Aim turns him toward the view." :
                @"Firing or aiming turns Sarge toward the view.";
        }
    }
    for (int j=0;j<3;++j) {
        UIView *v = _footer.arrangedSubviews[j];
        v.layer.cornerRadius = 9;
        v.layer.borderColor = accent().CGColor;
        v.layer.borderWidth = _focus == (NSInteger)_rows.count+j ? 2 : 0;
    }
    if (_focus < (NSInteger)_rows.count)
        [_scroll scrollRectToVisible:_items.arrangedSubviews[_focus].frame animated:NO];
}
- (void)adjust:(UIButton *)sender {
    _focus = labs(sender.tag)-1;
    [self change:sender.tag < 0 ? -1 : 1];
}
- (void)change:(NSInteger)delta {
    if (_focus >= (NSInteger)_rows.count) return;
    NSArray *row = _rows[_focus];
    NSString *key = row[0];
    if ([key isEqualToString:@"edit"]) { [self edit]; return; }
    NSArray *options = row[2];
    NSInteger index = [options indexOfObject:_draft[key]];
    NSInteger count = options.count;
    if (index == NSNotFound) index = 0;
    if ([key isEqualToString:@"scale"] || [row[3][0] hasSuffix:@"%"])
        index = std::clamp<NSInteger>(index+delta,0,count-1);
    else index = (index+delta+count)%count;
    _draft[key] = options[index];
    [self refreshRows];
}
- (void)edit {
    _editor = [_draft mutableCopy];
    _low = NO;
    _panel.hidden = YES;
    self.backgroundColor = [UIColor colorWithWhite:0 alpha:.25];
    _pad.hidden = NO;
    [_pad configure:_editor editing:YES];
    _tools = bar(@[action(@"Move toolbar",self,@selector(moveTools)),action(@"Reset",self,@selector(resetLayout)),
                   action(@"Cancel",self,@selector(discardLayout)),action(@"Done",self,@selector(doneLayout),YES)]);
    _tools.backgroundColor = surface();
    _tools.layer.cornerRadius = 10;
    [self addSubview:_tools];
    [self setNeedsLayout];
}
- (void)moveTools { _low = !_low; [self setNeedsLayout]; }
- (void)resetLayout {
    if (_pad.layoutKey) _editor[_pad.layoutKey] = @"default";
    [_pad configure:_editor editing:YES];
}
- (void)doneLayout { _draft = _editor; [self discardLayout]; }
- (void)discardLayout {
    [_tools removeFromSuperview]; _tools=nil; _editor=nil;
    [_pad resetTouches]; _pad.hidden = YES;
    self.backgroundColor = [UIColor colorWithWhite:0 alpha:.60];
    _panel.hidden = NO;
}
- (void)exitGame {
    if (_exit) { _quitting = YES; panelAction = true; return; }
    _exit = YES;
    _panel.hidden = YES;
    UIView *card = [UIView new];
    card.tag = 200;
    card.layer.cornerRadius = 16;
    card.backgroundColor = surface();
    card.frame = CGRectMake((self.bounds.size.width-344)/2,(self.bounds.size.height-164)/2,344,164);
    card.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleRightMargin |
        UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleBottomMargin;
    UILabel *title = textLabel(@"Return to the launcher?",20);
    title.frame = CGRectMake(18,16,308,29);
    UILabel *detail = textLabel(@"Unsaved game progress will be lost.",15);
    detail.frame = CGRectMake(18,50,308,26);
    UIStackView *buttons = bar(@[action(@"Stay",self,@selector(cancel)),action(@"Exit game",self,@selector(exitGame),YES)]);
    buttons.frame = CGRectMake(16,98,312,48);
    [card addSubview:title]; [card addSubview:detail]; [card addSubview:buttons]; [self addSubview:card];
}
- (void)cancel {
    if (_quitting) return;
    _applying = NO;
    if (_exit) { _exit=NO; [[self viewWithTag:200] removeFromSuperview]; _panel.hidden=NO; return; }
    if (_editor) { [self discardLayout]; return; }
    [_panel removeFromSuperview]; _panel=nil;
    _draft=nil; _pad.hidden=NO;
    self.backgroundColor = UIColor.clearColor;
    [_pad configure:preferences() editing:NO];
    paused=false;
}
- (void)apply {
    if (_editor) { [self doneLayout]; return; }
    if (!_exit) { _applying=YES; panelAction=true; }
}
- (void)tick {
    if (_quitting) {
        if (auto& fn=dream::host::host_controls().quit) fn();
        return;
    }
    if (!_applying) return;
    _applying=NO;
    auto& live = dreamcomp::settings();
    dreamcomp::Settings save;
    save.load(live.file());
    for (NSString *key in _draft) save.set(key.UTF8String,_draft[key].UTF8String);
    if (!save.save()) { _hint.text=@"Settings could not be saved. Check free storage."; return; }
    for (NSString *key in _draft) live.set(key.UTF8String,_draft[key].UTF8String);
    dreamcomp::apply_mobile_settings();
    [self cancel];
}
- (BOOL)handle:(const SDL_Event&)event {
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_F1)) {
        if (paused) [self cancel]; else [self openPanel];
        return YES;
    }
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN) return NO;
    auto b = event.gbutton.button;
    if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_MISC1) {
        if (paused) [self cancel]; else [self openPanel];
        return YES;
    }
    if (!paused) return NO;
    if (b == SDL_GAMEPAD_BUTTON_EAST) { [self cancel]; return YES; }
    if (_exit) { if (b == SDL_GAMEPAD_BUTTON_SOUTH) [self exitGame]; return YES; }
    if (_editor) {
        if (b == SDL_GAMEPAD_BUTTON_START || b == SDL_GAMEPAD_BUTTON_SOUTH) [self doneLayout];
        return YES;
    }
    if (b == SDL_GAMEPAD_BUTTON_START) { [self apply]; return YES; }
    if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
        _tabs.selectedSegmentIndex = (_tabs.selectedSegmentIndex+(b==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER?3:1))%4;
        [self buildRows];
        return YES;
    }
    NSInteger count = _rows.count;
    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) _focus = (_focus+count+2)%(count+3);
    if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) _focus = (_focus+1)%(count+3);
    if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
        NSInteger step = b == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? -1 : 1;
        if (_focus >= count) _focus=count+(_focus-count+step+3)%3;
        else if (![_rows[_focus][0] isEqualToString:@"edit"]) [self change:step];
    }
    if (b == SDL_GAMEPAD_BUTTON_SOUTH) {
        if (_focus == count) [self exitGame];
        else if (_focus == count+1) [self cancel];
        else if (_focus == count+2) [self apply];
        else [self change:1];
        return YES;
    }
    [self refreshRows];
    return YES;
}
@end

namespace {
// SDL runs these callbacks while the main thread pumps the game window. A
// synchronous call keeps event references valid and the guest parked until
// settings and the UIKit hierarchy agree. SDL calls directly in single-thread mode.
template<class F> void panelOnMain(F fn) {
    if (!SDL_RunOnMainThread([](void *context) {
        @autoreleasepool { (*static_cast<F *>(context))(); }
    }, &fn, true)) {
        std::fprintf(stderr,"iOS: main-thread panel callback failed: %s\n",SDL_GetError());
    }
}

struct MobilePanel final : dream::host::Extension {
    __strong ArmyOverlay *view = nil;
    const char* name() const override { return "iOS controls and settings"; }
    bool wants_overlay() override { return true; }
    bool guest_paused() override { return paused.load(); }
    bool overlay_open() override { return paused.load(); }

    void attach() {
        @autoreleasepool {
            int count = 0;
            SDL_Window **windows = SDL_GetWindows(&count);
            for (int i = 0; i < count; ++i) {
                if (!(SDL_GetWindowFlags(windows[i]) & SDL_WINDOW_VULKAN)) continue;
                UIWindow *native = (__bridge UIWindow *)SDL_GetPointerProperty(
                    SDL_GetWindowProperties(windows[i]), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
                UIView *base = native.rootViewController.view;
                if (!base) continue;
                view = [[ArmyOverlay alloc] initWithFrame:base.bounds];
                [base addSubview:view];
                [view activate];
                std::fprintf(stderr,"iOS: attached controls at %.0f x %.0f points\n",
                             base.bounds.size.width,base.bounds.size.height);
                break;
            }
            SDL_free(windows);
        }
    }
    void on_start(dream::System&) override {
        paused = false;
        panelAction = false;
        touch.reset();
        current = {};
        attach();
    }
    void on_vblank(dream::System&) override {
        if (!view) panelOnMain([this] { attach(); });
    }
    bool on_event(const void *raw) override {
        const auto& event = *static_cast<const SDL_Event *>(raw);
        if (event.type == SDL_EVENT_KEY_DOWN) {
            if (event.key.repeat || (event.key.key != SDLK_ESCAPE && event.key.key != SDLK_F1))
                return false;
        } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            if (!paused && event.gbutton.button != SDL_GAMEPAD_BUTTON_BACK &&
                event.gbutton.button != SDL_GAMEPAD_BUTTON_MISC1) return false;
        } else return false;
        bool handled = false;
        panelOnMain([&] { handled = [view handle:event]; });
        return handled;
    }
    void on_paused_tick() override {
        if (panelAction.exchange(false))
            panelOnMain([this] { [view tick]; });
    }
    void on_stop(dream::System&, const char*) override {
        [view stop];
        view = nil;
        paused = false;
        panelAction = false;
        touch.reset();
        current = {};
    }
} mobilePanel;
dream::host::Register registerMobilePanel(mobilePanel);
}
