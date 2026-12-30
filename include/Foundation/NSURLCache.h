#import <Foundation/NSObject.h>
#import <Foundation/NSLegacyIvarLayout.h>

NS_ASSUME_NONNULL_BEGIN

@class NSData, NSDictionary<KeyType, ObjectType>, NSString, NSURL, NSURLResponse;

typedef NS_ENUM(NSUInteger, NSURLCacheStoragePolicy) {
    NSURLCacheStorageAllowed,
    NSURLCacheStorageAllowedInMemoryOnly,
    NSURLCacheStorageNotAllowed,
};

@class NSData, NSDate, NSDictionary<KeyType, ObjectType>, NSURLRequest, NSURLResponse, NSURLSessionDataTask;

// DARLING: CFCachedURLResponseRef is CFNetwork's private type; SDK consumers,
// which may declare it themselves, see the ivar as a plain pointer
#ifdef DARLING
typedef struct _CFCachedURLResponse* CFCachedURLResponseRef;
#endif

NS_SWIFT_SENDABLE
@interface NSCachedURLResponse : NSObject <NSCoding, NSCopying>
{
    NS_EXTRA_IVARS_BEGIN(NSCachedURLResponse)
    NSURLResponse* _response;
#ifdef DARLING
    CFCachedURLResponseRef _cachedResponseRef;
#else
    void *_cachedResponseRef; // a CFCachedURLResponseRef
#endif
    NS_EXTRA_IVARS_END(NSCachedURLResponse)
}

- (id)initWithResponse:(NSURLResponse *)response data:(NSData *)data;
- (id)initWithResponse:(NSURLResponse *)response data:(NSData *)data userInfo:(nullable NSDictionary *)userInfo storagePolicy:(NSURLCacheStoragePolicy)storagePolicy;
@property (readonly, strong) NSURLResponse *response;
@property (readonly, copy) NSData *data;
@property (readonly, nullable, copy) NSDictionary *userInfo;
@property (readonly) NSURLCacheStoragePolicy storagePolicy;

@end

// DARLING: CFURLCacheRef is CFNetwork's private type; SDK consumers, which may
// declare it themselves, see the ivar as a plain pointer
#ifdef DARLING
typedef struct _CFURLCache* CFURLCacheRef;
#endif

NS_SWIFT_SENDABLE
@interface NSURLCache : NSObject
{
#ifdef DARLING
    CFURLCacheRef _cacheRef;
#else
    void *_cacheRef; // a CFURLCacheRef
#endif
}

@property (class, strong) NSURLCache *sharedURLCache;
+ (void)setSharedURLCache:(NSURLCache *)cache;
- (id)initWithMemoryCapacity:(NSUInteger)memoryCapacity diskCapacity:(NSUInteger)diskCapacity diskPath:(nullable NSString *)path;
- (id)initWithMemoryCapacity:(NSUInteger)memoryCapacity diskCapacity:(NSUInteger)diskCapacity directoryURL:(nullable NSURL *)directoryURL;
- (nullable NSCachedURLResponse *)cachedResponseForRequest:(NSURLRequest *)request;
- (void)storeCachedResponse:(NSCachedURLResponse *)cachedResponse forRequest:(NSURLRequest *)request;
- (void)removeCachedResponseForRequest:(NSURLRequest *)request;
- (void)removeAllCachedResponses;
@property NSUInteger memoryCapacity;
@property NSUInteger diskCapacity;
@property (readonly) NSUInteger currentMemoryUsage;
@property (readonly) NSUInteger currentDiskUsage;
- (void)removeCachedResponsesSinceDate:(NSDate *)date;

@end

@interface NSURLCache (NSURLSessionTaskAdditions)
- (void)storeCachedResponse:(NSCachedURLResponse *)cachedResponse forDataTask:(NSURLSessionDataTask *)dataTask;
#if __BLOCKS__
- (void)getCachedResponseForDataTask:(NSURLSessionDataTask *)dataTask completionHandler:(void (^)(NSCachedURLResponse * _Nullable cachedResponse))completionHandler;
#endif /* __BLOCKS__ */
- (void)removeCachedResponseForDataTask:(NSURLSessionDataTask *)dataTask;
@end

NS_ASSUME_NONNULL_END
