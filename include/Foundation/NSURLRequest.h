#import <Foundation/NSObject.h>
#import <Foundation/NSDate.h>

NS_ASSUME_NONNULL_BEGIN

@class NSDictionary<KeyType, ObjectType>, NSString;

@class NSData, NSDictionary<KeyType, ObjectType>, NSInputStream, NSString, NSURL;

typedef NS_ENUM(NSUInteger, NSURLRequestCachePolicy) {
    NSURLRequestUseProtocolCachePolicy                = 0,
    NSURLRequestReloadIgnoringLocalCacheData          = 1,
    NSURLRequestReloadIgnoringLocalAndRemoteCacheData = 4,
    NSURLRequestReloadIgnoringCacheData               = NSURLRequestReloadIgnoringLocalCacheData,
    NSURLRequestReturnCacheDataElseLoad               = 2,
    NSURLRequestReturnCacheDataDontLoad               = 3,
    NSURLRequestReloadRevalidatingCacheData           = 5,
};

typedef NS_ENUM(NSUInteger, NSURLRequestNetworkServiceType) {
    NSURLNetworkServiceTypeDefault    = 0,
    NSURLNetworkServiceTypeVoIP       = 1,
    NSURLNetworkServiceTypeVideo      = 2,
    NSURLNetworkServiceTypeBackground = 3,
    NSURLNetworkServiceTypeVoice      = 4
};

// Apple's NSURLRequestAttribution (macOS 12, iOS 15). It says whether the
// request comes from the user or from an app; only Foundation stores it.
typedef NS_ENUM(NSUInteger, NSURLRequestAttribution) {
    NSURLRequestAttributionDeveloper = 0,
    NSURLRequestAttributionUser      = 1
};

@class NSURLRequestInternal;

NS_SWIFT_SENDABLE
@interface NSURLRequest : NSObject <NSSecureCoding, NSCopying, NSMutableCopying>
{
    NSURLRequestInternal *_internal;
}

+ (id)requestWithURL:(NSURL *)URL;
+ (id)requestWithURL:(NSURL *)URL cachePolicy:(NSURLRequestCachePolicy)cachePolicy timeoutInterval:(NSTimeInterval)timeoutInterval;
- (id)initWithURL:(NSURL *)URL;
- (id)initWithURL:(NSURL *)URL cachePolicy:(NSURLRequestCachePolicy)cachePolicy timeoutInterval:(NSTimeInterval)timeoutInterval;
@property (nullable, readonly, copy) NSURL *URL;
@property (readonly) NSURLRequestCachePolicy cachePolicy;
@property (readonly) NSTimeInterval timeoutInterval;
@property (nullable, readonly, copy) NSURL *mainDocumentURL;
@property (readonly) NSURLRequestNetworkServiceType networkServiceType;
@property (readonly) BOOL allowsCellularAccess;
@property (readonly) BOOL allowsExpensiveNetworkAccess;
@property (readonly) BOOL allowsConstrainedNetworkAccess;
// These three are only stored: Darling's loading does not act on them, so DNS
// answers are not persisted, HTTP/3 is not attempted and cookies are not partitioned.
@property (readonly) BOOL allowsPersistentDNS;
@property (readonly) BOOL assumesHTTP3Capable;
@property (nullable, readonly, copy) NSString *cookiePartitionIdentifier;
@property (readonly) NSURLRequestAttribution attribution;

@end

NS_SWIFT_NONSENDABLE
@interface NSMutableURLRequest : NSURLRequest

@property (nullable, copy) NSURL *URL;
@property NSURLRequestCachePolicy cachePolicy;
@property NSTimeInterval timeoutInterval;
@property (nullable, copy) NSURL *mainDocumentURL;
@property NSURLRequestNetworkServiceType networkServiceType;
@property BOOL allowsCellularAccess;
@property BOOL allowsExpensiveNetworkAccess;
@property BOOL allowsConstrainedNetworkAccess;
@property BOOL allowsPersistentDNS;
@property BOOL assumesHTTP3Capable;
@property (nullable, copy) NSString *cookiePartitionIdentifier;
@property NSURLRequestAttribution attribution;

@end

@interface NSURLRequest (NSHTTPURLRequest)

@property (nullable, readonly, copy) NSString *HTTPMethod;
@property (nullable, readonly, copy) NSDictionary<NSString *, NSString *> *allHTTPHeaderFields;
- (nullable NSString *)valueForHTTPHeaderField:(NSString *)field;
@property (nullable, readonly, copy) NSData *HTTPBody;
@property (nullable, readonly, retain) NSInputStream *HTTPBodyStream;
@property (readonly) BOOL HTTPShouldHandleCookies;
@property (readonly) BOOL HTTPShouldUsePipelining;

@end

@interface NSMutableURLRequest (NSMutableHTTPURLRequest)

@property (nullable, copy) NSString *HTTPMethod;
@property (nullable, copy) NSDictionary<NSString *, NSString *> *allHTTPHeaderFields;
- (void)setValue:(nullable NSString *)value forHTTPHeaderField:(NSString *)field;
- (void)addValue:(NSString *)value forHTTPHeaderField:(NSString *)field;
@property (nullable, copy) NSData *HTTPBody;
@property (nullable, retain) NSInputStream *HTTPBodyStream;
@property BOOL HTTPShouldHandleCookies;
@property BOOL HTTPShouldUsePipelining;

@end

NS_ASSUME_NONNULL_END
