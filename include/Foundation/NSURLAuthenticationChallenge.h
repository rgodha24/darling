#import <Foundation/NSObject.h>
#import <Foundation/NSLegacyIvarLayout.h>

NS_ASSUME_NONNULL_BEGIN

@class NSError, NSURLCredential, NSURLProtectionSpace, NSURLResponse;

@class NSURLAuthenticationChallenge, NSURLCredential, NSURLProtectionSpace, NSURLResponse, NSError;

@protocol NSURLAuthenticationChallengeSender <NSObject>
@required

- (void)useCredential:(NSURLCredential *)credential forAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;
- (void)continueWithoutCredentialForAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;
- (void)cancelAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;

@optional

- (void)performDefaultHandlingForAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;
- (void)rejectProtectionSpaceAndContinueWithChallenge:(NSURLAuthenticationChallenge *)challenge;

@end

NS_SWIFT_SENDABLE
@interface NSURLAuthenticationChallenge : NSObject <NSCoding>
{
    NS_EXTRA_IVARS_BEGIN(NSURLAuthenticationChallenge)
    NSURLProtectionSpace *_protectionSpace;
    NSURLCredential *_proposedCredential;
    NSInteger _previousFailureCount;
    NSURLResponse *_failureResponse;
    NSError *_error;
    id<NSURLAuthenticationChallengeSender> _sender;
    NS_EXTRA_IVARS_END(NSURLAuthenticationChallenge)
}

- (id)initWithProtectionSpace:(NSURLProtectionSpace *)space proposedCredential:(nullable NSURLCredential *)credential previousFailureCount:(NSInteger)previousFailureCount failureResponse:(nullable NSURLResponse *)response error:(nullable NSError *)error sender:(id<NSURLAuthenticationChallengeSender>)sender;
- (id)initWithAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge sender:(id<NSURLAuthenticationChallengeSender>)sender;
@property (readonly, strong) NSURLProtectionSpace *protectionSpace;
@property (readonly, nullable, strong) NSURLCredential *proposedCredential;
@property (readonly) NSInteger previousFailureCount;
@property (readonly, nullable, strong) NSURLResponse *failureResponse;
@property (readonly, nullable, strong) NSError *error;
@property (readonly, nullable, strong) id<NSURLAuthenticationChallengeSender> sender;

@end

NS_ASSUME_NONNULL_END
