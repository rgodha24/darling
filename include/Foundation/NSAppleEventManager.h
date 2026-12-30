#ifndef NSAPPLEEVENTMANAGER_H
#define NSAPPLEEVENTMANAGER_H
#include <TargetConditionals.h>
// Apple Events are macOS-only: iOS has no AE framework and no NSAppleEvent* classes.
#if TARGET_OS_OSX
#include "NSAppleEventDescriptor.h"

// CoreServices.h can lead back here before the descriptor class is declared.
@class NSAppleEventDescriptor;

typedef const struct __NSAppleEventManagerSuspension *NSAppleEventManagerSuspensionID;

@interface NSAppleEventManager : NSObject

+ (nonnull NSAppleEventManager *)sharedAppleEventManager;

- (nonnull NSAppleEventDescriptor *)appleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
@property (nonatomic, readonly, retain, nullable) NSAppleEventDescriptor *currentAppleEvent;
@property (nonatomic, readonly, retain, nullable) NSAppleEventDescriptor *currentReplyAppleEvent;

- (OSErr)dispatchRawAppleEvent:(const AppleEvent *)theAppleEvent
                  withRawReply:(AppleEvent *)theReply
                 handlerRefCon:(UInt32)handlerRefcon;
- (void)removeEventHandlerForEventClass:(AEEventClass)eventClass
                             andEventID:(AEEventID)eventID;
- (nonnull NSAppleEventDescriptor *)replyAppleEventForSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (void)resumeWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (void)setCurrentAppleEventAndReplyEventWithSuspensionID:(NSAppleEventManagerSuspensionID)suspensionID;
- (void)setEventHandler:(nonnull id)handler
            andSelector:(nonnull SEL)handleEventSelector
          forEventClass:(AEEventClass)eventClass
             andEventID:(AEEventID)eventID;
- (NSAppleEventManagerSuspensionID)suspendCurrentAppleEvent;

@end

#endif /* TARGET_OS_OSX */
#endif
