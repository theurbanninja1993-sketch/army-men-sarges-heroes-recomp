#import "TouchView.h"
#import <GameController/GameController.h>
#include "PadLayout.h"

using namespace army::ios;
using Preferences = NSMutableDictionary<NSString *, NSString *>;
static UIColor *lime() { return [UIColor colorWithRed:.78 green:.92 blue:.50 alpha:1]; }
static Finger finger(UITouch *touch) { return reinterpret_cast<Finger>((__bridge void *)touch); }

// UIKit composites the buttons above Metal. A moving thumb updates only
// the corresponding knob, without redrawing a full-screen bitmap.
@implementation ArmyTouchView {
    PadLayout _pad;
    Preferences *_prefs;
    NSString *_layoutKey;
    NSMutableDictionary<NSNumber *, UIView *> *_rings;
    CGRect _area;
    BOOL _editing, _show, _modern, _hiddenGear;
    CGFloat _controlOpacity;
    Finger _drag;
    CGPoint _offset;
}
- (NSString *)layoutKey { return _layoutKey; }
- (void)hideGear {
    if (!_show && !_editing) { _hiddenGear = YES; _rings[@(Gear)].hidden = YES; }
}
- (void)reveal {
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hideGear) object:nil];
    _hiddenGear = NO;
    _rings[@(Gear)].hidden = NO;
    if (!_show && !_editing) [self performSelector:@selector(hideGear) withObject:nil afterDelay:4];
}
- (void)configure:(Preferences *)preferences editing:(BOOL)editing {
    _prefs = preferences;
    _editing = editing;
    NSString *mode = _prefs[@"touch_controls"] ?: @"auto";
    _show = editing || [mode isEqualToString:@"on"] ||
        ([mode isEqualToString:@"auto"] && !GCController.controllers.count);
    _modern = [_prefs[@"controller_mode"] isEqualToString:@"modern"];
    _controlOpacity = editing ? .85 : std::clamp(_prefs[@"touch_opacity"].doubleValue/100., .2, 1.);
    self.multipleTouchEnabled = YES;
    [self rebuild];
    [self reveal];
}
- (void)layoutSubviews {
    [super layoutSubviews];
    if (_prefs && !CGRectEqualToRect(_area, UIEdgeInsetsInsetRect(self.bounds,self.safeAreaInsets))) [self rebuild];
}
- (void)rebuild {
    [self resetTouches];
    for (UIView *view in _rings.allValues) [view removeFromSuperview];
    _rings = [NSMutableDictionary new];
    _area = UIEdgeInsetsInsetRect(self.bounds, self.safeAreaInsets);
    const float w = _area.size.width, h = _area.size.height;
    if (w <= 0 || h <= 0) return;
    _layoutKey = [NSString stringWithUTF8String:PadLayout::key(_modern,w,h).c_str()];
    _pad.configure(w,h,_show,_modern,(int)_prefs[@"touch_size"].integerValue,
                   (_prefs[_layoutKey] ?: @"default").UTF8String);
    for (auto& z : _pad.zones) {
        CGFloat r = z.r;
        UIView *ring = [[UIView alloc] initWithFrame:CGRectMake(0,0,2*r,2*r)];
        ring.userInteractionEnabled = NO;
        ring.center = CGPointMake(_area.origin.x+z.x, _area.origin.y+z.y);
        ring.layer.cornerRadius = r;
        ring.layer.borderWidth = MAX(1.4,_pad.unit*.004);
        ring.layer.borderColor = UIColor.whiteColor.CGColor;
        ring.backgroundColor = [UIColor colorWithWhite:.055 alpha:.66];
        ring.alpha = z.id == Gear ? .76 : _controlOpacity;
        if (z.id == Gear) ring.hidden = _hiddenGear;
        if (z.id == Look || z.id == Move) {
            UIView *knob = [[UIView alloc] initWithFrame:CGRectMake(0,0,.82*r,.82*r)];
            knob.center = CGPointMake(r,r);
            knob.backgroundColor = [UIColor colorWithWhite:1 alpha:.73];
            knob.layer.cornerRadius = r*.41;
            [ring addSubview:knob];
        } else if (z.id == Gear || z.id == Cross) {
            UIImageView *pic = [[UIImageView alloc] initWithImage:[UIImage systemImageNamed:z.id == Gear ? @"gearshape.fill" : @"dpad.fill"]];
            pic.frame = CGRectInset(ring.bounds,r*.22,r*.22);
            pic.contentMode = UIViewContentModeScaleAspectFit;
            pic.tintColor = UIColor.whiteColor;
            [ring addSubview:pic];
        } else {
            UILabel *label = [[UILabel alloc] initWithFrame:ring.bounds];
            label.text = [NSString stringWithUTF8String:z.label];
            label.textAlignment = NSTextAlignmentCenter;
            label.textColor = UIColor.whiteColor;
            label.font = [UIFont systemFontOfSize:r*(z.id==4?.46:z.label[1]?.75:1.0) weight:UIFontWeightBold];
            [ring addSubview:label];
        }
        _rings[@(z.id)] = ring;
        [self addSubview:ring];
    }
}
- (void)paint:(const Zone&)z {
    UIView *ring = _rings[@(z.id)];
    ring.center = CGPointMake(_area.origin.x+z.x, _area.origin.y+z.y);
    ring.alpha = z.owner ? .96 : z.id == Gear ? .76 : _controlOpacity;
    ring.layer.borderColor = (z.owner ? lime() : UIColor.whiteColor).CGColor;
    ring.backgroundColor = z.owner ? [UIColor colorWithRed:.2 green:.36 blue:.12 alpha:.78]
                                   : [UIColor colorWithWhite:.055 alpha:.66];
    if (z.id == Move || z.id == Look)
        ring.subviews.firstObject.center = CGPointMake(z.r*(1+z.dx*.51),z.r*(1+z.dy*.51));
}
- (void)resetTouches {
    _pad.clear();
    _drag = 0;
    for (auto& z : _pad.zones) [self paint:z];
    if (self.onDrag) self.onDrag(NO);
}
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if (_hiddenGear) { [self reveal]; return; }
    for (UITouch *touch in touches) {
        CGPoint p = [touch locationInView:self];
        float x = p.x-_area.origin.x, y = p.y-_area.origin.y;
        auto *z = _pad.hit(x,y);
        if (!z || _drag) continue;
        if (_editing) {
            _drag = finger(touch);
            _offset = CGPointMake(z->x-x,z->y-y);
            if (self.onDrag) self.onDrag(YES);
        } else if (z->id == Gear) {
            [self resetTouches];
            if (self.openSettings) self.openSettings();
            return;
        } else z->axis(x,y);
        z->owner = finger(touch);
        [self paint:*z];
    }
    if (!_editing) _pad.send();
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    for (UITouch *touch in touches) {
        CGPoint p = [touch locationInView:self];
        for (auto& z : _pad.zones) if (z.owner == finger(touch)) {
            float x = p.x-_area.origin.x, y = p.y-_area.origin.y;
            if (_editing) _pad.place(z, x+_offset.x, y+_offset.y);
            else z.axis(x,y);
            [self paint:z];
        }
    }
    if (!_editing) _pad.send();
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if (_editing) [self touchesMoved:touches withEvent:event];
    for (UITouch *touch in touches) {
        for (auto& z : _pad.zones) if (z.owner == finger(touch)) {
            z.owner = 0; z.dx = z.dy = 0;
            if (_editing) {
                _drag = 0;
                if (self.onDrag) self.onDrag(NO);
                if (!_pad.commit(z)) {
                    [self rebuild];
                    UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, @"Controls cannot overlap");
                    return;
                }
                _prefs[_layoutKey] = [NSString stringWithUTF8String:_pad.encode().c_str()];
                if (self.moveToolbar) self.moveToolbar(_area.origin.y+z.y,z.r);
            }
            [self paint:z];
        }
    }
    if (!_editing) _pad.send();
}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    if (_editing) [self rebuild]; else [self resetTouches];
}
@end
