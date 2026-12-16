#pragma once
#import <UIKit/UIKit.h>

@interface ArmyTouchView : UIView
@property(nonatomic,copy) void (^openSettings)(void);
@property(nonatomic,copy) void (^moveToolbar)(CGFloat center, CGFloat radius);
@property(nonatomic,copy) void (^onDrag)(BOOL dragging);
@property(nonatomic,readonly) NSString *layoutKey;
- (void)configure:(NSMutableDictionary<NSString *, NSString *> *)preferences editing:(BOOL)editing;
- (void)resetTouches;
- (void)reveal;
@end
