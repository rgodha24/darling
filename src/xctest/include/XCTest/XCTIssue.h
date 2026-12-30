#import <XCTest/XCTestDefines.h>

@class XCTAttachment;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, XCTIssueType) {
	XCTIssueTypeAssertionFailure = 0,
	XCTIssueTypeThrownError = 1,
	XCTIssueTypeUncaughtException = 2,
	XCTIssueTypePerformanceRegression = 3,
	XCTIssueTypeSystem = 4,
	XCTIssueTypeUnmatchedExpectedFailure = 5,
} NS_SWIFT_NAME(XCTIssueReference.IssueType);

NS_SWIFT_SENDABLE
@interface XCTSourceCodeLocation : NSObject <NSSecureCoding>
- (instancetype)initWithFileURL:(NSURL *)fileURL lineNumber:(NSInteger)lineNumber NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithFilePath:(NSString *)filePath lineNumber:(NSInteger)lineNumber;
- (instancetype)init NS_UNAVAILABLE;
@property (readonly) NSURL *fileURL;
@property (readonly) NSInteger lineNumber;
@end

NS_SWIFT_SENDABLE
@interface XCTSourceCodeContext : NSObject <NSSecureCoding>
- (instancetype)initWithLocation:(nullable XCTSourceCodeLocation *)location NS_DESIGNATED_INITIALIZER;
- (instancetype)init;
@property (readonly, nullable) XCTSourceCodeLocation *location;
@end

/// A failure of a test. Swift code uses the structure XCTIssue.
__attribute__((swift_bridge("XCTIssue"))) NS_SWIFT_NAME(XCTIssueReference)
@interface XCTIssue : NSObject <NSCopying, NSMutableCopying>

- (instancetype)initWithType:(XCTIssueType)type
		compactDescription:(NSString *)compactDescription
		detailedDescription:(nullable NSString *)detailedDescription
		sourceCodeContext:(XCTSourceCodeContext *)sourceCodeContext
		associatedError:(nullable NSError *)associatedError
		attachments:(NSArray<XCTAttachment *> *)attachments NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithType:(XCTIssueType)type compactDescription:(NSString *)compactDescription;
- (instancetype)init NS_UNAVAILABLE;

@property (readonly) XCTIssueType type;
/// A description without the values that vary between runs.
@property (readonly, copy) NSString *compactDescription;
@property (readonly, copy, nullable) NSString *detailedDescription;
@property (readonly, strong) XCTSourceCodeContext *sourceCodeContext;
@property (readonly, strong, nullable) NSError *associatedError;
@property (readonly, copy) NSArray<XCTAttachment *> *attachments;

@end

NS_SWIFT_NAME(XCTMutableIssueReference)
@interface XCTMutableIssue : XCTIssue
@property (readwrite) XCTIssueType type;
@property (readwrite, copy) NSString *compactDescription;
@property (readwrite, copy, nullable) NSString *detailedDescription;
@property (readwrite, strong) XCTSourceCodeContext *sourceCodeContext;
@property (readwrite, strong, nullable) NSError *associatedError;
@property (readwrite, copy) NSArray<XCTAttachment *> *attachments;
- (void)addAttachment:(XCTAttachment *)attachment NS_SWIFT_NAME(add(_:));
@end

NS_ASSUME_NONNULL_END
