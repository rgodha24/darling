#import <Foundation/NSObject.h>

#import <AppKit/NSUserInterfaceItemIdentification.h>

@class NSCoder, NSError, NSString, NSWindow;

@protocol NSWindowRestoration <NSObject>
#if __BLOCKS__
+ (void) restoreWindowWithIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier
                               state: (nonnull NSCoder *) state
                   completionHandler: (void (^)(NSWindow *window, NSError *error)) completionHandler;
#endif /* __BLOCKS__ */
@end
