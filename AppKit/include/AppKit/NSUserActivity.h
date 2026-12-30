#import <AppKit/AppKitExport.h>
#import <Foundation/Foundation.h>

APPKIT_EXPORT NSString *const NSUserActivityDocumentURLKey;

@class NSUserActivity;

NS_ASSUME_NONNULL_BEGIN

// What an application delegate hands back to have the state of an activity restored; see NSResponder.
@protocol NSUserActivityRestoring <NSObject>
- (void) restoreUserActivityState: (NSUserActivity *) userActivity;
@end

NS_ASSUME_NONNULL_END
