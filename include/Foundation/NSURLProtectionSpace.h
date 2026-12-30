#import <Foundation/NSObject.h>
#import <Security/Security.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSString;

@class NSString, NSArray<ObjectType>;

FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceHTTP;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceHTTPS;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceFTP;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceHTTPProxy;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceHTTPSProxy;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceFTPProxy;
FOUNDATION_EXPORT NSString * const NSURLProtectionSpaceSOCKSProxy;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodDefault;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodHTTPBasic;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodHTTPDigest;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodHTMLForm;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodNTLM;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodNegotiate;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodClientCertificate;
FOUNDATION_EXPORT NSString * const NSURLAuthenticationMethodServerTrust;
// NSURLAuthenticationMethodOAuth
// NSURLAuthenticationMethodXMobileMeAuthToken

@class NSURLProtectionSpaceInternal;

NS_SWIFT_SENDABLE
@interface NSURLProtectionSpace : NSObject <NSCoding, NSCopying>
{
    NSURLProtectionSpaceInternal *_internal;
}
- (id)initWithHost:(NSString *)host port:(NSInteger)port protocol:(nullable NSString *)protocol realm:(nullable NSString *)realm authenticationMethod:(nullable NSString *)authenticationMethod;
- (id)initWithProxyHost:(NSString *)host port:(NSInteger)port type:(nullable NSString *)type realm:(nullable NSString *)realm  authenticationMethod:(nullable NSString *)authenticationMethod;
@property (readonly, nullable, copy) NSString *realm;
@property (readonly) BOOL receivesCredentialSecurely;
- (BOOL)isProxy;
@property (readonly, copy) NSString *host;
@property (readonly) NSInteger port;
@property (readonly, nullable, copy) NSString *proxyType;
@property (readonly, nullable, copy) NSString *protocol;
@property (readonly, copy) NSString *authenticationMethod;

@end

@interface NSURLProtectionSpace (NSClientCertificateSpace)

@property (readonly, nullable, copy) NSArray<NSData *> *distinguishedNames;

@end

@interface NSURLProtectionSpace(NSServerTrustValidationSpace)

@property (readonly, nullable) SecTrustRef serverTrust;

@end

NS_ASSUME_NONNULL_END
