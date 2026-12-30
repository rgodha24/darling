/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSObject.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSRunLoop.h>

@class NSMutableArray, NSArray, NSTimer;

typedef NS_ENUM(NSUInteger, NSAnimationCurve) {
    NSAnimationEaseInOut,
    NSAnimationEaseIn,
    NSAnimationEaseOut,
    NSAnimationLinear,
};

typedef NS_ENUM(NSUInteger, NSAnimationBlockingMode) {
    NSAnimationBlocking,
    NSAnimationNonblocking,
    NSAnimationNonblockingThreaded
};

typedef float NSAnimationProgress;

APPKIT_EXPORT NSNotificationName const NSAnimationProgressMarkNotification;
// the key of the single entry in the notification's userInfo: an NSNumber
// holding the mark that was reached
APPKIT_EXPORT NSString *NSAnimationProgressMark;

APPKIT_EXPORT NSString *NSAnimationTriggerOrderIn;
APPKIT_EXPORT NSString *NSAnimationTriggerOrderOut;

@protocol NSAnimatablePropertyContainer

+ defaultAnimationForKey: (NSString *) key;

- (nonnull instancetype) animator;
@property (nonatomic, copy, nonnull) NSDictionary *animations;

- animationForKey: (NSString *) key;


@end

#define _NS_SIDE_NSAnimation 0, 1,
@interface NSAnimation : NSObject <NSCopying> {
    NSTimeInterval _duration;
    NSAnimationCurve _curve;
    float _frameRate;
    NSAnimationBlockingMode _blockingMode;
    id _delegate;
    NSMutableArray *_progressMarks;
    float _currentValue;
    NSAnimationProgress _currentProgress;
    NSArray *_runLoopModes;
    BOOL _isAnimating;
    NSTimer *_timer;
    NSTimeInterval _startTime;
    NS_LEGACY_IVAR_PAD(_NSAnimationReserved, 16)
    NS_EXTRA_IVARS_BEGIN(NSAnimation)
    // links between animations; none of these references is retained, the
    // animations remove themselves from each other's links in -dealloc
    NSAnimation *_startAnimation;
    NSAnimation *_stopAnimation;
    NSMutableArray *_linkedAnimations;
    // the progress up to which the marks and links were reported in the running pass, and whether
    // a mark exactly at it still counts
    float _markLow;
    BOOL _markLowInclusive;
    NS_SIDE_IVARS_END(NSAnimation)
}

- initWithDuration: (NSTimeInterval) duration
        animationCurve: (NSAnimationCurve) curve;

@property (nonatomic) NSTimeInterval duration;
@property (nonatomic) NSAnimationCurve animationCurve;
@property (nonatomic) float frameRate;
@property (nonatomic) NSAnimationBlockingMode animationBlockingMode;
- delegate;
@property (nonatomic, copy, nonnull) NSArray<NSNumber *> *progressMarks;

- (void) setDelegate: delegate;
- (void) addProgressMark: (NSAnimationProgress) mark;
- (void) removeProgressMark: (NSAnimationProgress) mark;

@property (nonatomic) NSAnimationProgress currentProgress;
@property (nonatomic, readonly) float currentValue;
@property (readonly, getter=isAnimating) BOOL animating;
@property (nonatomic, readonly, copy, nullable) NSArray<NSRunLoopMode> *runLoopModesForAnimating;


- (void) clearStartAnimation;
- (void) clearStopAnimation;

- (void) startAnimation;
- (void) stopAnimation;

- (void) startWhenAnimation: (nonnull NSAnimation *) animation
            reachesProgress: (NSAnimationProgress) progress;
- (void) stopWhenAnimation: (nonnull NSAnimation *) animation
           reachesProgress: (NSAnimationProgress) progress;

@end

@protocol NSAnimationDelegate <NSObject>
@optional
- (BOOL) animationShouldStart: (nonnull NSAnimation *) animation;
- (float) animation: (nonnull NSAnimation *) animation
        valueForProgress: (NSAnimationProgress) progress;
- (void) animation: (nonnull NSAnimation *) animation
        didReachProgressMark: (NSAnimationProgress) progress;
- (void) animationDidEnd: (nonnull NSAnimation *) animation;
- (void) animationDidStop: (nonnull NSAnimation *) animation;
@end

#import <AppKit/NSViewAnimation.h>
