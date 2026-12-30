#import <XCTest/XCTestDefines.h>

@class XCTAttachment;

NS_ASSUME_NONNULL_BEGIN

/// A named part of a test.
@protocol XCTActivity <NSObject>
@property (readonly, copy) NSString *name;
- (void)addAttachment:(XCTAttachment *)attachment NS_SWIFT_NAME(add(_:));
@end

@protocol XCTActivityAttachments <XCTActivity>
@end

@interface XCTContext : NSObject
+ (void)runActivityNamed:(NSString *)name block:(void (NS_NOESCAPE ^)(id<XCTActivity> activity))block NS_REFINED_FOR_SWIFT;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_ASSUME_NONNULL_END
