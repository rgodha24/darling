#import <Foundation/NSObject.h>
#import <Security/Security.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSString;

@class NSString, NSArray<ObjectType>;

typedef NS_ENUM(NSUInteger, NSURLCredentialPersistence) {
    NSURLCredentialPersistenceNone,
    NSURLCredentialPersistenceForSession,
    NSURLCredentialPersistencePermanent,
    NSURLCredentialPersistenceSynchronizable
};

NS_SWIFT_SENDABLE
@interface NSURLCredential : NSObject <NSCoding, NSCopying>

@property (readonly) NSURLCredentialPersistence persistence;

@end

@interface NSURLCredential (NSInternetPassword)

+ (NSURLCredential *)credentialWithUser:(NSString *)user password:(NSString *)password persistence:(NSURLCredentialPersistence)persistence;
- (id)initWithUser:(NSString *)user password:(NSString *)password persistence:(NSURLCredentialPersistence)persistence;
@property (readonly, nullable, copy) NSString *user;
@property (readonly, nullable, copy) NSString *password;
@property (readonly) BOOL hasPassword;

@end

@interface NSURLCredential (NSClientCertificate)

+ (NSURLCredential *)credentialWithIdentity:(SecIdentityRef)identity certificates:(nullable NSArray *)certArray persistence:(NSURLCredentialPersistence)persistence NS_AVAILABLE(10_6, 3_0);
- (id)initWithIdentity:(SecIdentityRef)identity certificates:(nullable NSArray *)certArray persistence:(NSURLCredentialPersistence) persistence NS_AVAILABLE(10_6, 3_0);
@property (readonly, nullable) SecIdentityRef identity;
@property (readonly, copy) NSArray *certificates;

@end

@interface NSURLCredential(NSServerTrust)

+ (NSURLCredential *)credentialForTrust:(SecTrustRef)trust;
- (id)initWithTrust:(SecTrustRef)trust;

@end

NS_ASSUME_NONNULL_END
