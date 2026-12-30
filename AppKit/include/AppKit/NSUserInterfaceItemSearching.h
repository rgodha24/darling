#import <AppKit/NSApplication.h>
#import <Foundation/NSObject.h>

@protocol NSUserInterfaceItemSearching <NSObject>

// TODO

@end

@interface NSApplication (NSUserInterfaceItemSearching)
- (void) registerUserInterfaceItemSearchHandler: (nonnull id<NSUserInterfaceItemSearching>) handler;
- (void) unregisterUserInterfaceItemSearchHandler: (nonnull id<NSUserInterfaceItemSearching>) handler;
@end
