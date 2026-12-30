#import <Foundation/NSObject.h>

#import <Foundation/NSRunLoop.h>
NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>;

@class NSNotification, NSNotificationCenter, NSArray<ObjectType>, NSMutableArray<ObjectType>;

typedef NS_ENUM(NSUInteger, NSPostingStyle) {
    NSPostWhenIdle = 1,
    NSPostASAP = 2,
    NSPostNow = 3
};

typedef NS_ENUM(NSUInteger, NSNotificationCoalescing) {
    NSNotificationNoCoalescing = 0,
    NSNotificationCoalescingOnName = 1,
    NSNotificationCoalescingOnSender = 2
};

@interface NSNotificationQueue : NSObject
{
    NSNotificationCenter *_notificationCenter;
    NSMutableArray *_asapQueue;
    NSMutableArray *_asapObs;
    NSMutableArray *_idleQueue;
    NSMutableArray *_idleObs;
}

@property (class, readonly, strong) NSNotificationQueue *defaultQueue;
- (id)initWithNotificationCenter:(NSNotificationCenter *)notificationCenter;
- (void)enqueueNotification:(NSNotification *)notification postingStyle:(NSPostingStyle)postingStyle;
- (void)enqueueNotification:(NSNotification *)notification postingStyle:(NSPostingStyle)postingStyle coalesceMask:(NSNotificationCoalescing)coalesceMask forModes:(nullable NSArray<NSRunLoopMode> *)modes;
- (void)dequeueNotificationsMatching:(NSNotification *)notification coalesceMask:(NSUInteger)coalesceMask;

@end

NS_ASSUME_NONNULL_END
