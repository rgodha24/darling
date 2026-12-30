#import <Foundation/NSObject.h>
#import <Foundation/NSURLCache.h>
#import <Foundation/NSLegacyIvarLayout.h>

NS_ASSUME_NONNULL_BEGIN

@class NSCachedURLResponse, NSURLRequest;

@class NSCachedURLResponse, NSError, NSMutableURLRequest, NSURLAuthenticationChallenge;
@class NSURLConnection, NSURLProtocol, NSURLRequest, NSURLResponse;

@protocol NSURLProtocolClient <NSObject>

- (void)URLProtocol:(NSURLProtocol *)protocol wasRedirectedToRequest:(NSURLRequest *)request redirectResponse:(NSURLResponse *)redirectResponse;
- (void)URLProtocol:(NSURLProtocol *)protocol cachedResponseIsValid:(NSCachedURLResponse *)cachedResponse;
- (void)URLProtocol:(NSURLProtocol *)protocol didReceiveResponse:(NSURLResponse *)response cacheStoragePolicy:(NSURLCacheStoragePolicy)policy;
- (void)URLProtocol:(NSURLProtocol *)protocol didLoadData:(NSData *)data;
- (void)URLProtocolDidFinishLoading:(NSURLProtocol *)protocol;
- (void)URLProtocol:(NSURLProtocol *)protocol didFailWithError:(NSError *)error;
- (void)URLProtocol:(NSURLProtocol *)protocol didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;
- (void)URLProtocol:(NSURLProtocol *)protocol didCancelAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;

@end

@interface NSURLProtocol : NSObject
{
    NS_EXTRA_IVARS_BEGIN(NSURLProtocol)
    NSCachedURLResponse *_cachedResponse;
    NSURLRequest *_request;
    id <NSURLProtocolClient> _client;
    NS_EXTRA_IVARS_END(NSURLProtocol)
}

+ (BOOL)canInitWithRequest:(NSURLRequest *)request;
+ (NSURLRequest *)canonicalRequestForRequest:(NSURLRequest *)request;
+ (BOOL)requestIsCacheEquivalent:(NSURLRequest *)a toRequest:(NSURLRequest *)b;
+ (nullable id)propertyForKey:(NSString *)key inRequest:(NSURLRequest *)request;
+ (void)setProperty:(id)value forKey:(NSString *)key inRequest:(NSMutableURLRequest *)request;
+ (void)removePropertyForKey:(NSString *)key inRequest:(NSMutableURLRequest *)request;
+ (BOOL)registerClass:(Class)protocolClass;
+ (void)unregisterClass:(Class)protocolClass;
- (id)initWithRequest:(NSURLRequest *)request cachedResponse:(nullable NSCachedURLResponse *)cachedResponse client:(nullable id <NSURLProtocolClient>)client;
@property (readonly, nullable, strong) id <NSURLProtocolClient> client;
@property (readonly, strong) NSURLRequest *request;
@property (readonly, nullable, strong) NSCachedURLResponse *cachedResponse;
- (void)startLoading;
- (void)stopLoading;

@end

NS_ASSUME_NONNULL_END
