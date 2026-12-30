#import <XCTest/XCTestDefines.h>

@class XCTIssue;

NS_ASSUME_NONNULL_BEGIN

@interface XCTExpectedFailure : NSObject
- (instancetype)init NS_UNAVAILABLE;
@property (readonly, copy, nullable) NSString *failureReason;
@property (readonly, copy) XCTIssue *issue;
@end

@interface XCTExpectedFailureOptions : NSObject
/// Chooses the issues that are expected. Every issue is when it is nil.
@property (copy, nullable) BOOL (^issueMatcher)(XCTIssue *issue);
@property (getter=isEnabled) BOOL enabled;
/// Whether it is a failure when no issue matches.
@property (getter=isStrict) BOOL strict;
+ (instancetype)nonStrictOptions NS_SWIFT_NAME(nonStrict());
@end

/// Expects a failure in the rest of the test.
XCT_EXPORT void XCTExpectFailure(NSString *_Nullable failureReason) NS_REFINED_FOR_SWIFT;
XCT_EXPORT void XCTExpectFailureWithOptions(NSString *_Nullable failureReason, XCTExpectedFailureOptions *options) NS_REFINED_FOR_SWIFT;
/// Expects a failure in the block.
XCT_EXPORT void XCTExpectFailureInBlock(NSString *_Nullable failureReason, void (NS_NOESCAPE ^failingBlock)(void)) NS_REFINED_FOR_SWIFT;
XCT_EXPORT void XCTExpectFailureWithOptionsInBlock(NSString *_Nullable failureReason, XCTExpectedFailureOptions *options, void (NS_NOESCAPE ^failingBlock)(void)) NS_REFINED_FOR_SWIFT;

NS_ASSUME_NONNULL_END
