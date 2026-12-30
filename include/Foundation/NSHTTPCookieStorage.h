#import <Foundation/NSObject.h>
#import <Foundation/NSNotification.h>

#import <Foundation/NSArray.h>
@class NSHTTPCookie;

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSHTTPCookie, NSSortDescriptor, NSURL;

@class NSArray<ObjectType>, NSDate, NSHTTPCookie, NSURL, NSURLSessionTask;

typedef NS_ENUM(NSUInteger, NSHTTPCookieAcceptPolicy) {
    NSHTTPCookieAcceptPolicyAlways,
    NSHTTPCookieAcceptPolicyNever,
    NSHTTPCookieAcceptPolicyOnlyFromMainDocumentDomain
};

FOUNDATION_EXPORT NSNotificationName const NSHTTPCookieManagerAcceptPolicyChangedNotification;
FOUNDATION_EXPORT NSNotificationName const NSHTTPCookieManagerCookiesChangedNotification;

@class NSHTTPCookieStorageInternal;

// The one ivar of Apple's public header: the storage's state lives in an
// object of CFNetwork's private class.
NS_SWIFT_SENDABLE
@interface NSHTTPCookieStorage : NSObject
{
@private
    NSHTTPCookieStorageInternal *_internal;
}

@property (class, readonly, strong) NSHTTPCookieStorage *sharedHTTPCookieStorage;

@property (nullable, readonly, copy) NSArray<NSHTTPCookie *> *cookies;
- (void)setCookie:(NSHTTPCookie *)cookie;
- (void)deleteCookie:(NSHTTPCookie *)cookie;
- (nullable NSArray<NSHTTPCookie *> *)cookiesForURL:(NSURL *)URL;
- (void)setCookies:(NSArray<NSHTTPCookie *> *)cookies forURL:(nullable NSURL *)URL mainDocumentURL:(nullable NSURL *)mainDocumentURL;
@property NSHTTPCookieAcceptPolicy cookieAcceptPolicy;
- (void)removeCookiesSinceDate:(NSDate *)date;
- (NSArray<NSHTTPCookie *> *)sortedCookiesUsingDescriptors:(NSArray<NSSortDescriptor *> *) sortOrder;

@end

// The cookies of a task's requests and responses; NSURLSession goes through
// these, so a subclass can see and change them.
@interface NSHTTPCookieStorage (NSURLSessionTaskAdditions)
- (void)storeCookies:(NSArray<NSHTTPCookie *> *)cookies forTask:(NSURLSessionTask *)task;
#if __BLOCKS__
- (void)getCookiesForTask:(NSURLSessionTask *)task completionHandler:(void (^)(NSArray *cookies))completionHandler;
#endif /* __BLOCKS__ */
@end

NS_ASSUME_NONNULL_END
