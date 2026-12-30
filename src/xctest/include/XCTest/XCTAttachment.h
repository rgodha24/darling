#import <XCTest/XCTestDefines.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, XCTAttachmentLifetime) {
	XCTAttachmentLifetimeKeepAlways = 0,
	XCTAttachmentLifetimeDeleteOnSuccess = 1,
} NS_SWIFT_NAME(XCTAttachment.Lifetime);

/// Data from a test. The command line runner keeps attachments only for the observers of the test.
@interface XCTAttachment : NSObject

- (instancetype)init NS_UNAVAILABLE;
- (instancetype)initWithUniformTypeIdentifier:(nullable NSString *)identifier
		name:(nullable NSString *)name
		payload:(nullable NSData *)payload
		userInfo:(nullable NSDictionary *)userInfo NS_DESIGNATED_INITIALIZER;
+ (instancetype)attachmentWithData:(NSData *)payload NS_SWIFT_NAME(init(data:));
+ (instancetype)attachmentWithData:(NSData *)payload uniformTypeIdentifier:(NSString *)identifier NS_SWIFT_NAME(init(data:uniformTypeIdentifier:));
+ (instancetype)attachmentWithString:(NSString *)string NS_SWIFT_NAME(init(string:));
+ (instancetype)attachmentWithPlistObject:(id)object NS_SWIFT_NAME(init(plistObject:));
+ (nullable instancetype)attachmentWithContentsOfFileAtURL:(NSURL *)url NS_SWIFT_NAME(init(contentsOfFile:));

@property (readonly, copy) NSString *uniformTypeIdentifier;
@property (copy, nullable) NSString *name;
@property (copy, nullable) NSDictionary *userInfo;
@property XCTAttachmentLifetime lifetime;

@end

NS_ASSUME_NONNULL_END
