/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSTouch.h>
#import <Foundation/Foundation.h>

@class NSEvent, NSGestureRecognizer, NSPressureConfiguration, NSView;
@protocol NSGestureRecognizerDelegate;

typedef NS_ENUM(NSInteger, NSGestureRecognizerState) {
    NSGestureRecognizerStatePossible = 0,
    NSGestureRecognizerStateBegan,
    NSGestureRecognizerStateChanged,
    NSGestureRecognizerStateEnded,
    NSGestureRecognizerStateCancelled,
    NSGestureRecognizerStateFailed,
    NSGestureRecognizerStateRecognized = NSGestureRecognizerStateEnded,
} NS_SWIFT_NAME(NSGestureRecognizer.State);

// NSWindow gives a recognizer the mouse and gesture events aimed at its view or
// the view's subviews, before the view itself gets them. Recognizers don't
// delay or cancel the view's events (the delays properties are kept, but have
// no effect), and failure requirements aren't modelled.
#define _NSGESTURERECOGNIZER_IVARS \
    id _target; \
    SEL _action; \
    NSGestureRecognizerState _state; \
    id<NSGestureRecognizerDelegate> _delegate; \
    BOOL _enabled; \
    NSView *_view; \
    NSEvent *_lastEvent; \
    unsigned int _delayedEvents; \
    NSPressureConfiguration *_pressureConfiguration; \
    NSTouchTypeMask _allowedTouchTypes; \
    NSString *_name;

@interface NSGestureRecognizer : NSObject <NSCoding>
#if !__OBJC2__
{
    _NSGESTURERECOGNIZER_IVARS
    NS_LEGACY_IVAR_PAD(_NSGestureRecognizerReserved, 24)
}
#endif

- (nonnull instancetype) initWithTarget: (nullable id) target action: (nullable SEL) action NS_DESIGNATED_INITIALIZER;
- (nullable instancetype) initWithCoder: (nonnull NSCoder *) coder NS_DESIGNATED_INITIALIZER;

@property (assign, nullable) id target;
@property (nullable) SEL action;
@property(readonly) NSGestureRecognizerState state;
@property (assign, nullable) id<NSGestureRecognizerDelegate> delegate;
@property(getter=isEnabled) BOOL enabled;
@property (readonly, nullable) NSView *view;
@property (retain, nonnull) NSPressureConfiguration *pressureConfiguration;

// The defaults depend on the class: see each subclass.
@property BOOL delaysPrimaryMouseButtonEvents;
@property BOOL delaysSecondaryMouseButtonEvents;
@property BOOL delaysOtherMouseButtonEvents;
@property BOOL delaysKeyEvents;
@property BOOL delaysMagnificationEvents;
@property BOOL delaysRotationEvents;

- (NSPoint) locationInView: (nullable NSView *) view;

@property (copy, nullable) NSString *name;
@property(readonly) NSEventModifierFlags modifierFlags;

// Only NSTouchTypeMaskDirect is supported.
@property NSTouchTypeMask allowedTouchTypes;

@end

@protocol NSGestureRecognizerDelegate <NSObject>
@optional
- (BOOL) gestureRecognizerShouldBegin: (nonnull NSGestureRecognizer *) gestureRecognizer;
- (BOOL) gestureRecognizer: (nonnull NSGestureRecognizer *) gestureRecognizer
        shouldAttemptToRecognizeWithEvent: (nonnull NSEvent *) event;
- (BOOL) gestureRecognizer: (nonnull NSGestureRecognizer *) gestureRecognizer
        shouldRecognizeSimultaneouslyWithGestureRecognizer: (nonnull NSGestureRecognizer *) otherGestureRecognizer;
- (BOOL) gestureRecognizer: (nonnull NSGestureRecognizer *) gestureRecognizer
        shouldRequireFailureOfGestureRecognizer: (nonnull NSGestureRecognizer *) otherGestureRecognizer;
- (BOOL) gestureRecognizer: (nonnull NSGestureRecognizer *) gestureRecognizer
        shouldBeRequiredToFailByGestureRecognizer: (nonnull NSGestureRecognizer *) otherGestureRecognizer;
- (BOOL) gestureRecognizer: (nonnull NSGestureRecognizer *) gestureRecognizer
        shouldReceiveTouch: (nonnull NSTouch *) touch;
@end

@interface NSGestureRecognizer (NSSubclassUse)

// Began and Changed send the action; so do Ended (Recognized) and Cancelled,
// after which NSWindow resets the recognizer once the event is dispatched.
@property(readwrite) NSGestureRecognizerState state;

- (void) reset;

- (BOOL) canPreventGestureRecognizer: (nonnull NSGestureRecognizer *) preventedGestureRecognizer;
- (BOOL) canBePreventedByGestureRecognizer: (nonnull NSGestureRecognizer *) preventingGestureRecognizer;
- (BOOL) shouldRequireFailureOfGestureRecognizer: (nonnull NSGestureRecognizer *) otherGestureRecognizer;
- (BOOL) shouldBeRequiredToFailByGestureRecognizer: (nonnull NSGestureRecognizer *) otherGestureRecognizer;

- (void) mouseDown: (nonnull NSEvent *) event NS_SWIFT_NAME(mouseDown(with:));
- (void) rightMouseDown: (nonnull NSEvent *) event NS_SWIFT_NAME(rightMouseDown(with:));
- (void) otherMouseDown: (nonnull NSEvent *) event NS_SWIFT_NAME(otherMouseDown(with:));
- (void) mouseUp: (nonnull NSEvent *) event NS_SWIFT_NAME(mouseUp(with:));
- (void) rightMouseUp: (nonnull NSEvent *) event NS_SWIFT_NAME(rightMouseUp(with:));
- (void) otherMouseUp: (nonnull NSEvent *) event NS_SWIFT_NAME(otherMouseUp(with:));
- (void) mouseDragged: (nonnull NSEvent *) event NS_SWIFT_NAME(mouseDragged(with:));
- (void) rightMouseDragged: (nonnull NSEvent *) event NS_SWIFT_NAME(rightMouseDragged(with:));
- (void) otherMouseDragged: (nonnull NSEvent *) event NS_SWIFT_NAME(otherMouseDragged(with:));
- (void) magnifyWithEvent: (nonnull NSEvent *) event;
- (void) rotateWithEvent: (nonnull NSEvent *) event;
- (void) mouseCancelled: (nonnull NSEvent *) event NS_SWIFT_NAME(mouseCancelled(with:));
- (void) keyDown: (nonnull NSEvent *) event NS_SWIFT_NAME(keyDown(with:));
- (void) keyUp: (nonnull NSEvent *) event NS_SWIFT_NAME(keyUp(with:));
- (void) flagsChanged: (nonnull NSEvent *) event NS_SWIFT_NAME(flagsChanged(with:));
- (void) tabletPoint: (nonnull NSEvent *) event NS_SWIFT_NAME(tabletPoint(with:));
- (void) pressureChangeWithEvent: (nonnull NSEvent *) event;
- (void) touchesBeganWithEvent: (nonnull NSEvent *) event;
- (void) touchesMovedWithEvent: (nonnull NSEvent *) event;
- (void) touchesEndedWithEvent: (nonnull NSEvent *) event;
- (void) touchesCancelledWithEvent: (nonnull NSEvent *) event;

@end
