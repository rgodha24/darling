#import <Foundation/NSObject.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>, NSNumber, NSString;

@class NSArray<ObjectType>, NSDate, NSDictionary<KeyType, ObjectType>, NSString, NSURL;

FOUNDATION_EXPORT NSString * const NSHTTPCookieName;
FOUNDATION_EXPORT NSString * const NSHTTPCookieValue;
FOUNDATION_EXPORT NSString * const NSHTTPCookieOriginURL;
FOUNDATION_EXPORT NSString * const NSHTTPCookieVersion;
FOUNDATION_EXPORT NSString * const NSHTTPCookieDomain;
FOUNDATION_EXPORT NSString * const NSHTTPCookiePath;
FOUNDATION_EXPORT NSString * const NSHTTPCookieSecure;
FOUNDATION_EXPORT NSString * const NSHTTPCookieExpires;
FOUNDATION_EXPORT NSString * const NSHTTPCookieComment;
FOUNDATION_EXPORT NSString * const NSHTTPCookieCommentURL;
FOUNDATION_EXPORT NSString * const NSHTTPCookieDiscard;
FOUNDATION_EXPORT NSString * const NSHTTPCookieMaximumAge;
FOUNDATION_EXPORT NSString * const NSHTTPCookiePort;

typedef NSString * NSHTTPCookiePropertyKey NS_TYPED_EXTENSIBLE_ENUM;
// the values of a cookie's SameSite policy (macOS 10.15)
typedef NSString * NSHTTPCookieStringPolicy NS_TYPED_ENUM;

// Value: NSHTTPCookieSameSiteLax or NSHTTPCookieSameSiteStrict; a cookie
// without it has no SameSite policy.
FOUNDATION_EXPORT NSHTTPCookiePropertyKey const NSHTTPCookieSameSitePolicy;
FOUNDATION_EXPORT NSHTTPCookieStringPolicy const NSHTTPCookieSameSiteLax;
FOUNDATION_EXPORT NSHTTPCookieStringPolicy const NSHTTPCookieSameSiteStrict;

// DARLING: CFHTTPCookieRef is CFNetwork's private type; SDK consumers, which may
// declare it themselves, see the ivar as a plain pointer
#ifdef DARLING
typedef struct __CFHTTPCookie *CFHTTPCookieRef;
#endif

NS_SWIFT_SENDABLE
@interface NSHTTPCookie : NSObject
{
#ifdef DARLING
    CFHTTPCookieRef  _cookiePrivate;
#else
    void *_cookiePrivate; // a CFHTTPCookieRef
#endif
}

+ (nullable NSHTTPCookie *)cookieWithProperties:(NSDictionary<NSHTTPCookiePropertyKey, id> *)properties;
+ (NSDictionary<NSString *, NSString *> *)requestHeaderFieldsWithCookies:(NSArray<NSHTTPCookie *> *)cookies;
+ (NSArray<NSHTTPCookie *> *)cookiesWithResponseHeaderFields:(NSDictionary<NSString *, NSString *> *)headerFields forURL:(NSURL *)URL;
- (nullable id)initWithProperties:(NSDictionary<NSHTTPCookiePropertyKey, id> *)properties;
@property (nullable, readonly, copy) NSDictionary<NSHTTPCookiePropertyKey, id> *properties;
@property (readonly) NSUInteger version;
@property (readonly, copy) NSString *name;
@property (readonly, copy) NSString *value;
@property (nullable, readonly, copy) NSDate *expiresDate;
@property (readonly, getter=isSessionOnly) BOOL sessionOnly;
@property (readonly, copy) NSString *domain;
@property (readonly, copy) NSString *path;
@property (readonly, getter=isSecure) BOOL secure;
@property (readonly, getter=isHTTPOnly) BOOL HTTPOnly;
@property (nullable, readonly, copy) NSString *comment;
@property (nullable, readonly, copy) NSURL *commentURL;
@property (nullable, readonly, copy) NSArray<NSNumber *> *portList;
// NSHTTPCookieSameSiteLax, NSHTTPCookieSameSiteStrict or nil (macOS 10.15)
@property (readonly, copy) NSHTTPCookieStringPolicy sameSitePolicy;

@end

NS_ASSUME_NONNULL_END
